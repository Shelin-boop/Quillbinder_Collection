// The words of an on-screen keyboard (Android 0.109.2; ./qb_v0109c_tests [folder [random rounds]]; exit code = number of failed checks).
// Such a keyboard holds the word at the cursor, and Qt's part for Android took the word out of the text for that time: a save was without
// it, and a bold word, a comment or a footnote lost its format when it came back. A stand-in keyboard sends here what Qt's part sends
// (qandroidinputcontext.cpp, Qt 6.11 and 6.12); the case A-W07 of the system test does it with the real one.
//   - a word that is marked stays in the text, with its format, its comment and its footnote, also in the file of a save
//   - what is written is in the text letter by letter, one word one undo step, with the marks and corrections of typed keys
//   - a word corrected by the keyboard, letters and words deleted, a text from its clipboard, an emoji, a selection written over
//   - Undo while a word is marked: the keyboard reads the text again, nothing is doubled
//   - a shared document is asked for before the first letter, and no letter gets lost or changes its place
//   - a text that may not be changed stays as it is; the plain fields, the notes of a mind map, fields of one line
//   - (Android 0.113.0) a window one writes in goes up above the keyboard with its buttons, and none of them moves away under a finger
//   - (Android 0.113.0) a text that is lower than the room above the keyboard is a tall field for Qt, or the window would go up at each tap into it;
//     a view that lies behind the keyboard as a whole (a document's notes, the lower one of two editors) is a small one, so that the window goes up
//   - (Android 0.115.0) a small field in a tall window that the keyboard lies over; a window whose texts need more height than Qt gave it
//   - (Android 0.113.0) the menus under a pen and a mouse: a submenu stays open while the pointer is on its way into it, whenever Qt's second for it ends
//   - 200 random rounds of such a keyboard against a text that is changed as Android's own fields change it
#include "android/Mobile.h"
#include "ui/ColorPickButton.h"
#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "text/TextProps.h"
#include "ui/AppSettings.h"
#include "ui/EditorPane.h"
#include "ui/MainWindow.h"
#include "ui/MindMapScene.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QCompleter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QIcon>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QMenu>
#include <QMutex>
#include <QPlainTextEdit>
#include <QPointingDevice>
#include <QPushButton>
#include <QRandomGenerator>
#include <QScopeGuard>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QVBoxLayout>
#include <QWindow>
#include <qpa/qwindowsysteminterface.h>

#include <cstdio>
#include <dlfcn.h>
#include <functional>
#include <unwind.h>
#include <memory>
#include <utility>

using namespace qb;

static int failures = 0;

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(12000)));
    }
    std::fflush(stdout);
}

static void settle(int ms = 100)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(5);
    }
}

// ================================================================ the stand-in for the on-screen keyboard and Qt's part for Android
class Keyboard
{
public:
    explicit Keyboard(QObject *text) : m_to(text)
    {
        mobile::setKeyboardForTest([this] { letGo(); },
                                   [this] {
                                       ++again;
                                       letGo();
                                       clear();
                                       return true;
                                   });
    }
    ~Keyboard() { mobile::setKeyboardForTest({}, {}); }

    int again = 0;                  // how often the program asked it to read the text again
    std::function<void()> between;  // called after every event

    int cursor() const { return blockStart() + ask(Qt::ImCursorPosition).toInt(); }
    int anchor() const { return blockStart() + ask(Qt::ImAnchorPosition).toInt(); }

    // it writes a word, or changes the one it holds
    void write(const QString &text)
    {
        Step step(this);
        const int at = qMin(cursor(), anchor());
        if (!m_word.isEmpty() && cursor() != anchor())
            place(ask(Qt::ImCursorPosition).toInt());
        if (m_start < 0)
            m_start = at;
        const int old = int(m_word.size());
        const bool held = m_held >= 0;
        m_word = text;
        if (!text.isEmpty() && !text.contains(QLatin1Char('\n'))) {
            m_held = m_start + int(text.size());
            QInputMethodEvent e(text, {{QInputMethodEvent::TextFormat, 0, int(text.size()), underlined()}, {QInputMethodEvent::Cursor, int(text.size()), 1}});
            if (old > 0 && !held)
                e.setCommitString({}, m_start - at, old);
            send(&e);
        } else {
            m_held = -1;
            QInputMethodEvent e;
            if (held)
                e.setCommitString(text);
            else
                e.setCommitString(text, m_start - at, old);
            if (text.isEmpty())
                clear();
            send(&e);
        }
    }
    // it is done with the word
    void finish()
    {
        Step step(this);
        letGo();
        clear();
    }
    void give(const QString &text)
    {
        Step step(this);
        write(text);
        finish();
    }
    // it takes a finished word of the text (a tap into the word)
    void mark(int from, int to)
    {
        Step step(this);
        finish();
        const QVariant before = ask(Qt::ImTextBeforeCursor), after = ask(Qt::ImTextAfterCursor);
        if (before.isValid() && after.isValid())
            m_word = (before.toString() + after.toString()).mid(from - cursor() + int(before.toString().size()), to - from);
        else
            m_word = ask(Qt::ImSurroundingText).toString().mid(from - blockStart(), to - from);
        m_start = from;
    }
    void select(int from, int to)
    {
        Step step(this);
        letGo();
        QInputMethodEvent e({}, {{QInputMethodEvent::Selection, from - blockStart(), to - from}});
        send(&e);
    }
    void deleteBefore(int letters) // (as Qt does it when nothing is marked)
    {
        Step step(this);
        letGo();
        QInputMethodEvent e;
        e.setCommitString({}, -letters, letters);
        send(&e);
    }
    // letter by letter
    void type(const QString &word)
    {
        for (int i = 1; i <= word.size(); ++i)
            write(word.left(i));
    }

private:
    struct Step { // (Qt marks the word again when the keyboard is through with one step)
        explicit Step(Keyboard *k) : keyboard(k) { ++k->m_steps; }
        ~Step()
        {
            if (--keyboard->m_steps == 0)
                keyboard->take();
        }
        Keyboard *keyboard;
    };
    static QTextCharFormat underlined()
    {
        QTextCharFormat f;
        f.setFontUnderline(true);
        return f;
    }
    QVariant ask(Qt::InputMethodQuery what) const
    {
        QInputMethodQueryEvent q(what);
        QCoreApplication::sendEvent(m_to, &q);
        return q.value(what);
    }
    int blockStart() const // (a field of one line has no such number)
    {
        const QVariant at = ask(Qt::ImAbsolutePosition);
        return at.isValid() ? at.toInt() - ask(Qt::ImCursorPosition).toInt() : 0;
    }
    void send(QInputMethodEvent *e)
    {
        QCoreApplication::sendEvent(m_to, e);
        if (between)
            between();
    }
    void place(int inBlock)
    {
        QInputMethodEvent e({}, {{QInputMethodEvent::Selection, inBlock, 0}});
        send(&e);
    }
    void clear()
    {
        m_word.clear();
        m_start = m_held = -1;
    }
    void take()
    {
        if (m_held >= 0 || m_word.isEmpty() || m_word.contains(QLatin1Char('\n')))
            return;
        const int at = cursor();
        if (at != anchor() || at < m_start || at > m_start + m_word.size())
            return;
        m_held = at;
        QInputMethodEvent e(m_word, {{QInputMethodEvent::Cursor, at - m_start, 1}, {QInputMethodEvent::TextFormat, 0, int(m_word.size()), underlined()}});
        e.setCommitString({}, m_start - at, int(m_word.size()));
        send(&e);
    }
    void letGo()
    {
        if (m_held < 0)
            return;
        const int at = m_held - blockStart();
        m_held = -1;
        QInputMethodEvent back;
        back.setCommitString(m_word);
        send(&back);
        place(at);
    }

    QObject *m_to;
    QString m_word;     // the word it holds
    int m_start = -1;   // ... where it begins
    int m_held = -1;    // the cursor, while Qt has the word out of the text
    int m_steps = 0;
};

static QString plain(const QTextDocument *d) { return d->toPlainText(); }

// the pieces of the text with what a writer sees or can lose: *bold*, {note's words}
static QString pieces(const QTextDocument *d)
{
    QString s;
    for (QTextBlock b = d->begin(); b.isValid(); b = b.next()) {
        if (b != d->begin())
            s += QLatin1Char('/');
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextCharFormat f = it.fragment().charFormat();
            QString t = it.fragment().text();
            if (f.fontWeight() >= QFont::Bold)
                t = QLatin1Char('*') + t + QLatin1Char('*');
            if (isLinkedNote(NoteKind(f.intProperty(props::NoteKind))))
                t += QLatin1Char('{') + f.stringProperty(props::NoteText) + QLatin1Char('}');
            s += t;
        }
    }
    return s;
}

// ================================================================ the menus under a pen and a mouse (android/MobileTouch.cpp)
// What happens to a menu while it opens, with the times, and who hides it: the functions on the way there, as far as the libraries name them
class MenuWatch : public QObject
{
public:
    explicit MenuWatch(QWidget *menu)
        : m_menu(menu)
    {
        m_time.start();
        qApp->installEventFilter(this);
        connect(qApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow *w) { note(QStringLiteral("keys to ") + nameOf(w)); });
        connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) { note(QStringLiteral("app state %1").arg(int(s))); });
    }
    QString said() const { return m_said.join(QStringLiteral(" | ")); }
    void note(const QString &what)
    {
        if (m_said.size() < 40)
            m_said << QStringLiteral("%1 ms: ").arg(m_time.elapsed()) + what;
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        switch (e->type()) {
        case QEvent::Show: case QEvent::Hide: case QEvent::Close:
            if (o->isWidgetType() && static_cast<QWidget *>(o)->isWindow() && !o->inherits("QTipLabel")) {
                const QString what = e->type() == QEvent::Show ? QStringLiteral("shown") : e->type() == QEvent::Hide ? QStringLiteral("hidden") : QStringLiteral("closed");
                note((o == m_menu ? QStringLiteral("the menu") : QString::fromLatin1(o->metaObject()->className())) + QLatin1Char(' ') + what
                     + (o == m_menu && e->type() == QEvent::Hide ? QStringLiteral(" by ") + way() : QString()));
            }
            break;
        case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease: case QEvent::ApplicationDeactivate: case QEvent::OrientationChange: case QEvent::WindowDeactivate:
            if (o->isWindowType() || o == qApp)
                note(QStringLiteral("event %1 to %2").arg(int(e->type())).arg(o == qApp ? QStringLiteral("the program") : nameOf(static_cast<QWindow *>(o))));
            break;
        case QEvent::Expose:
            if (o->isWindowType())
                note(QStringLiteral("%1 can%2 be drawn").arg(nameOf(static_cast<QWindow *>(o)), static_cast<QWindow *>(o)->isExposed() ? QString() : QStringLiteral("not")));
            break;
        default: break;
        }
        return false;
    }

private:
    static QString nameOf(const QWindow *w) { return w ? w->objectName() : QStringLiteral("none"); }
    static QString way()
    {
        struct Frames { void *at[60]; int n = 0; } f;
        _Unwind_Backtrace([](_Unwind_Context *c, void *to) {
            auto *f = static_cast<Frames *>(to);
            if (f->n < 60)
                f->at[f->n++] = reinterpret_cast<void *>(_Unwind_GetIP(c));
            return f->n < 60 ? _URC_NO_REASON : _URC_END_OF_STACK;
        }, &f);
        QStringList l;
        for (int i = 2; i < f.n; ++i) {
            Dl_info d;
            if (dladdr(f.at[i], &d) && d.dli_sname)
                l << QString::fromLatin1(d.dli_sname).left(60);
            else
                l << QStringLiteral("%1+%2").arg(d.dli_fname ? QFileInfo(QString::fromLocal8Bit(d.dli_fname)).fileName() : QStringLiteral("?")).arg(quintptr(f.at[i]) - quintptr(d.dli_fbase), 0, 16);
        }
        return l.join(QStringLiteral(" < "));
    }

    QWidget *m_menu;
    QElapsedTimer m_time;
    QStringList m_said;
};

// what Qt says of its windows' surfaces (it says some of it on Android's own thread)
struct SurfaceLog
{
    static void add(const QString &text)
    {
        const QMutexLocker lock(&s_mutex);
        if (s_said.size() < 60)
            s_said << QTime::currentTime().toString(QStringLiteral("ss.zzz ")) + text;
    }
    static QString take()
    {
        const QMutexLocker lock(&s_mutex);
        return std::exchange(s_said, {}).join(QStringLiteral(" | "));
    }

private:
    static inline QMutex s_mutex;
    static inline QStringList s_said;
};

struct MenuHand
{
    QMenu top{QStringLiteral("Groups")};
    QList<QMenu *> subs;
    QList<QAction *> rows;
    QString ran;
    QWidget *below;
    explicit MenuHand(QWidget *under)
        : below(under)
    {
        // (more entries than fit on the screen, as in Change Icon: the pen's press then waits until the pen goes up, and by then the submenu
        // has come by itself, so that the lift falls on an entry whose submenu is open)
        top.setStyleSheet(QStringLiteral("QMenu { menu-scrollable: 1; }"));
        const int many = qMax(6, QGuiApplication::primaryScreen()->geometry().height() / 12);
        for (int i = 0; i < many; ++i) {
            QMenu *sub = top.addMenu(QStringLiteral("Group number %1").arg(i + 1));
            for (int k = 0; k < 4; ++k)
                sub->addAction(QStringLiteral("Entry %1 of group %2").arg(k + 1).arg(i + 1));
            QObject::connect(sub, &QMenu::triggered, sub, [this](QAction *a) { ran = a->text(); });
            subs << sub;
            rows << sub->menuAction();
        }
    }
    static QPoint in(QMenu *m, QAction *a) { return m->mapToGlobal(m->actionGeometry(a).center()); }
    // the pointer at a place of the screen, as Android tells it: to the window that lies there
    void point(const QPoint &at, QEvent::Type type = QEvent::MouseMove, bool pen = true)
    {
        static QPointingDevice *stylus = new QPointingDevice(QStringLiteral("test-stylus"), 31, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                                             QInputDevice::Capability::Position | QInputDevice::Capability::Hover, 1, 3);
        static QPointingDevice *mouse = new QPointingDevice(QStringLiteral("test-mouse"), 32, QInputDevice::DeviceType::Mouse, QPointingDevice::PointerType::Generic,
                                                            QInputDevice::Capability::Position | QInputDevice::Capability::Hover, 1, 3);
        QWidget *to = top.geometry().contains(at) ? &top : below;
        for (QMenu *s : std::as_const(subs))
            if (s->isVisible() && s->geometry().contains(at))
                to = s;
        const bool press = type == QEvent::MouseButtonPress, button = type != QEvent::MouseMove; // (a pen above the glass comes as a mouse on Android)
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            to->windowHandle(), pen && button ? stylus : mouse, to->mapFromGlobal(at), at, press ? Qt::LeftButton : Qt::NoButton, button ? Qt::LeftButton : Qt::NoButton, type);
    }
    void tap(const QPoint &at, bool pen, const QMenu *until = nullptr)
    {
        for (int i = 6; i >= 0; --i) // (Qt's menus take no click before the pointer has moved in them)
            point(at - QPoint(i % 3, 0), QEvent::MouseMove, pen);
        point(at, QEvent::MouseButtonPress, pen);
        if (until)
            QTest::qWaitFor([&] { return until->isVisible(); }, 600);
        QTest::qWait(40);
        point(at, QEvent::MouseButtonRelease, pen);
    }
    QString how; // what happened when the submenu did not open
    qint64 cameAfter = -1; // ms until the menu could be drawn
    static QStringList &heard() // (what MobileTouch.cpp says of each press)
    {
        static QStringList l;
        return l;
    }
    bool open(const QPoint &at, int group, bool pen)
    {
        ran.clear();
        heard().clear();
        MenuWatch watch(&top);
        QElapsedTimer t;
        t.start();
        top.popup(at);
        if (!QTest::qWaitFor([this] { return top.isVisible() && top.windowHandle() && top.windowHandle()->isExposed(); }, 3000)) {
            // (run 52924199503: it was shown, nothing hid it, and it could not be drawn; whether it comes later or not at all says whose fault that is)
            const bool late = QTest::qWaitFor([this] { return top.isVisible() && top.windowHandle() && top.windowHandle()->isExposed(); }, 20000);
            how = QStringLiteral("the menu did not come within 3 s, %1: %2; Qt: %3")
                      .arg(late ? QStringLiteral("but after %1 ms").arg(t.elapsed()) : QStringLiteral("nor within 23 s"), watch.said(), SurfaceLog::take());
            return false;
        }
        const QRect came = top.geometry();
        const qint64 shown = cameAfter = t.elapsed();
        QTest::qWait(150);
        const QPoint row = in(&top, rows[group]);
        if (pen) {
            tap(row, pen, subs[group]);
        } else { // (a mouse only rests there, and moves a little when the submenu has come)
            point(row - QPoint(3, 0), QEvent::MouseMove, pen);
            point(row - QPoint(2, 0), QEvent::MouseMove, pen);
        }
        const qint64 tapped = t.elapsed();
        const bool there = QTest::qWaitFor([&] { return subs[group]->isVisible(); }, 2000);
        const auto place = [](const QRect &r) { return QStringLiteral("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()); };
        QStringList open;
        for (QMenu *s : std::as_const(subs))
            if (s->isVisible())
                open << s->title();
        how = QStringLiteral("menu %1 after %2 ms, now %3 (%4), its entry at %5,%6, now at %7,%8, tapped after %9 ms")
                  .arg(place(came)).arg(shown).arg(place(top.geometry()), top.isVisible() ? QStringLiteral("open") : QStringLiteral("closed"))
                  .arg(row.x()).arg(row.y()).arg(in(&top, rows[group]).x()).arg(in(&top, rows[group]).y()).arg(tapped)
              + QStringLiteral("; open: ") + open.join(QLatin1Char('+')) + QStringLiteral("; ") + heard().join(QStringLiteral(" | ")) + QStringLiteral("; ") + watch.said();
        QTest::qWait(20);
        if (!pen)
            point(row, QEvent::MouseMove, pen);
        return there;
    }
    void close()
    {
        for (QMenu *s : std::as_const(subs))
            s->close();
        top.close();
        QTest::qWait(100);
    }
};

static void menusUnderAPointer(QWidget *under, const QPoint &place)
{
    MenuHand m(under);
    static QtMessageHandler before = nullptr;
    before = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &c, const QString &text) {
        if (text.startsWith(QLatin1String("fingers:")))
            MenuHand::heard() << text;
        if (before)
            before(type, c, text);
    });
    const auto back = qScopeGuard([] { qInstallMessageHandler(before); });
    for (const bool pen : {true, false}) {
        const QString who = pen ? QStringLiteral("pen: ") : QStringLiteral("mouse: ");
        const int group = 1;
        m.point(place, QEvent::MouseButtonPress, pen); // (what was pressed last says whose pointer it is)
        m.point(place, QEvent::MouseButtonRelease, pen);
        QMenu *sub = m.subs[group];
        const auto away = [&] { return QPoint(sub->geometry().right() + 60, sub->geometry().center().y()); };       // beside all menus
        const auto next = [&] { return MenuHand::in(&m.top, m.rows[group + 1]); };                                   // the entry below
        // 1. the pointer comes beside the menus, or over the next entry, just before Qt's second is over
        for (const bool beside : {true, false}) {
            const QString where = who + (beside ? QStringLiteral("beside the menus: ") : QStringLiteral("over the next entry: "));
            QStringList lost, wrong;
            int late = 0;
            for (int i = 0; i < 5; ++i) { // (Qt's second begins with the tap: one of these meets its end)
                const int rest = 890 + 40 * i;
                if (!m.open(place, group, pen)) {
                    lost << QStringLiteral("%1 ms: not opened: %2").arg(rest).arg(m.how);
                    m.close();
                    continue;
                }
                QTest::qWait(rest - 40);
                QElapsedTimer gone;
                gone.start();
                m.point(beside ? away() : next(), QEvent::MouseMove, pen);
                QTest::qWait(60);
                const bool stayed = sub->isVisible();
                m.point(MenuHand::in(sub, sub->actions().at(1)), QEvent::MouseMove, pen);
                if (gone.elapsed() > 500 && ++late < 6) { // (a busy tablet: that was no passing any more)
                    m.close();
                    --i;
                    continue;
                }
                if (!stayed)
                    lost << QStringLiteral("%1 ms").arg(rest);
                QTest::qWait(30);
                if (sub->isVisible())
                    m.tap(MenuHand::in(sub, sub->actions().at(2)), pen);
                if (!QTest::qWaitFor([&] { return !m.ran.isEmpty(); }, 400) || m.ran != QStringLiteral("Entry 3 of group 2"))
                    wrong << QStringLiteral("%1 ms: \"%2\"").arg(rest).arg(m.ran);
                m.close();
            }
            check(lost.isEmpty(), where + QStringLiteral("the submenu stays open while the pointer passes"), lost.join(QStringLiteral(", ")));
            check(wrong.isEmpty(), where + QStringLiteral("... and the tap there reaches its entry"), wrong.join(QStringLiteral(", ")));
        }
        // 2. what stays as it was: the pointer that rests on another entry opens that one's submenu; a mouse that goes away closes it after a second
        check(m.open(place, group, pen), who + QStringLiteral("(the submenu opens)"), m.how);
        m.point(next(), QEvent::MouseMove, pen);
        m.point(next() + QPoint(20, 0), QEvent::MouseMove, pen);
        check(QTest::qWaitFor([&] { return m.subs[group + 1]->isVisible() && !sub->isVisible(); }, 3000), who + QStringLiteral("resting on the next entry opens its submenu"));
        m.close();
        check(m.open(place, group, pen), who + QStringLiteral("(the submenu opens)"), m.how);
        m.point(away(), QEvent::MouseMove, pen);
        m.point(away() + QPoint(3, 0), QEvent::MouseMove, pen);
        const bool gone = QTest::qWaitFor([&] { return !sub->isVisible(); }, 2600);
        check(gone != pen, who + (pen ? QStringLiteral("taken away beside the menus, the submenu waits for it") : QStringLiteral("away beside the menus, the submenu closes as ever")));
        m.close();
    }
}

static QByteArray contentsOf(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0109cTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0109cTest"));
    QApplication app(argc, argv);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.backupOnClose = false;
    as.backupOnOpen = false;
    as.smartQuotes = as.smartDashes = true;
    as.save();
    theme::apply();
    mobile::installCare();
    templates::Info blank;
    for (const auto &t : templates::all())
        if (t.id == QLatin1String("blank"))
            blank = t;

    // ================================================================ the editor of a project
    for (const bool rtf : {false, true}) {
        const QString in = rtf ? QStringLiteral("RTF project: ") : QStringLiteral("Markdown project: ");
        QTemporaryDir td;
        QString err;
        auto p = templates::createProject(blank, td.path(), QStringLiteral("Keyboard"), &err);
        const QString id = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Work"))->id;
        QTextCursor(p->docs()->text(id)).insertText(QStringLiteral("x"));
        if (rtf)
            p->docs()->convertStorage(StorageFormat::Rtf, &err);
        p->save(&err);
        const QString path = p->indexPath();
        p.reset();
        MainWindow w;
        w.resize(1100, 760);
        w.show();
        settle(200);
        w.openProject(path);
        settle(400);
        Project *wp = w.project();
        TextEditor *e = nullptr;
        if (wp)
            for (EditorPane *pane : w.findChildren<EditorPane *>())
                if (pane->isVisible() && !e) {
                    pane->showItems({wp->item(id)}, false, int(ViewMode::Single));
                    settle(250);
                    e = pane->currentEditor();
                }
        check(e != nullptr, in + QStringLiteral("(the text is open)"), err);
        if (!e)
            return failures;
        w.activateWindow();
        e->setFocus();
        settle(50);
        if (auto *button = w.findChild<ColorPickButton *>(QStringLiteral("textColorButton")); button && !rtf) { // (Android 0.115.0) Android's Back closes the colors, it does not put the program away
            QTest::mouseClick(button, Qt::LeftButton);
            settle(200);
            const bool open = button->popup() && button->popup()->isVisible();
            QKeyEvent back(QEvent::KeyPress, Qt::Key_Back, Qt::NoModifier), up(QEvent::KeyRelease, Qt::Key_Back, Qt::NoModifier);
            const bool taken = QCoreApplication::sendEvent(w.windowHandle(), &back);
            QCoreApplication::sendEvent(w.windowHandle(), &up);
            settle(100);
            check(open && taken && !button->popup()->isVisible() && w.isVisible(), QStringLiteral("Android's Back closes the colors of the format bar and goes no further"));
            QTest::mouseClick(button, Qt::LeftButton);
            settle(200);
            check(button->popup() && button->popup()->isVisible(), QStringLiteral("... and the button opens them again"));
            button->hidePopup();
        } else {
            check(rtf, QStringLiteral("(the button for the text color is there)"));
        }
        QTextDocument *d = e->document();
        const auto cursorTo = [&](int anchor, int position) {
            QTextCursor c(d);
            c.setPosition(anchor);
            c.setPosition(position, QTextCursor::KeepAnchor);
            e->setTextCursor(c);
        };
        const auto fill = [&](const QString &text) {
            QTextCursor c(d);
            c.select(QTextCursor::Document);
            c.insertText(QStringLiteral("."), QTextCharFormat());
            c.select(QTextCursor::Document);
            c.insertText(text, QTextCharFormat());
            d->clearUndoRedoStacks();
            cursorTo(int(text.size()), int(text.size()));
        };
        // "The word and the remark, a source here.": a bold word, a comment, a footnote
        const auto fillNotes = [&] {
            fill(QStringLiteral("The word and the remark, a source here."));
            cursorTo(4, 8);
            QTextCharFormat bold;
            bold.setFontWeight(QFont::Bold);
            e->mergeCurrentCharFormat(bold);
            cursorTo(17, 23);
            e->addLinkedNote(NoteKind::Comment, QStringLiteral("What the comment says"));
            cursorTo(27, 33);
            e->addLinkedNote(NoteKind::LinkedFootnote, QStringLiteral("What the footnote says"));
            d->clearUndoRedoStacks();
            cursorTo(0, 0);
        };
        const QString noted = QStringLiteral("The *word* and the remark{What the comment says}, a source{What the footnote says} here.");

        // ---- a tap into a word: the keyboard marks it, and later hands it back
        fillNotes();
        check(pieces(d) == noted, in + QStringLiteral("(the text has a bold word, a comment and a footnote)"), pieces(d));
        {
            Keyboard k(e);
            QStringList lacking;
            k.between = [&] {
                if (pieces(d) != noted)
                    lacking << pieces(d);
            };
            for (const auto &[from, to] : {std::pair(4, 8), std::pair(17, 23), std::pair(27, 33)}) {
                cursorTo(from + 2, from + 2);
                k.mark(from, to);
            }
            check(lacking.isEmpty() && k.cursor() == 29, in + QStringLiteral("a word the keyboard marks stays in the text"), lacking.join(QLatin1String("\n      ")));
            k.finish();
            check(pieces(d) == noted && !d->isUndoAvailable(), in + QStringLiteral("... it is still bold, still has its comment and its footnote, and is no change of the text"), pieces(d));

            // ---- a save while the keyboard holds a word
            k.between = {};
            const auto saved = [&] {
                wp->docs()->saveDirty(&err);
                return contentsOf(wp->docs()->textPath(id));
            };
            cursorTo(39, 39);
            k.type(QStringLiteral("xyz"));
            const QByteArray written = saved();
            k.finish();
            cursorTo(19, 19);
            k.mark(17, 23);
            QTextCursor(d).insertText(QStringLiteral("Now "));
            const QByteArray marked = saved();
            check(written.contains("here.xyz") && marked.contains("remark") && marked.contains("Now "), in + QStringLiteral("a save has the word that is being written and the one that is marked"),
                  QString::fromUtf8(written.right(600) + "\n----\n" + marked.right(600)));
            k.finish();
        }

        // ---- letters into such words
        fillNotes();
        {
            Keyboard k(e);
            cursorTo(6, 6);
            k.mark(4, 8);
            k.write(QStringLiteral("woXrd"));
            k.finish();
            cursorTo(20, 20);
            k.mark(18, 24);
            k.write(QStringLiteral("remarks"));
            k.finish();
            const QString is = pieces(d);
            check(is.startsWith(QLatin1String("The *woXrd* and the remark")) && is.contains(QLatin1String("{What the comment says}"))
                      && is.contains(QLatin1String("source{What the footnote says}")) && plain(d) == QLatin1String("The woXrd and the remarks, a source here."),
                  in + QStringLiteral("a letter written into a bold word is bold, a longer word keeps its comment"), is);
        }

        // ---- writing
        fill(QStringLiteral("Start "));
        {
            Keyboard k(e);
            QStringList steps;
            k.between = [&] { steps << plain(d); };
            k.type(QStringLiteral("house"));
            k.give(QStringLiteral("house "));
            k.between = {};
            steps.removeDuplicates();
            check(steps == QStringList{QStringLiteral("Start h"), QStringLiteral("Start ho"), QStringLiteral("Start hou"), QStringLiteral("Start hous"),
                                       QStringLiteral("Start house"), QStringLiteral("Start house ")},
                  in + QStringLiteral("each letter of a new word is in the text at once"), steps.join(QLatin1String(" | ")));
            check(k.cursor() == 12 && k.again == 0, in + QStringLiteral("... the cursor is behind it, and the keyboard goes on undisturbed"), QStringLiteral("%1, %2").arg(k.cursor()).arg(k.again));
            e->undo();
            const QString one = plain(d);
            e->redo();
            check(one == QLatin1String("Start ") && plain(d) == QLatin1String("Start house "), in + QStringLiteral("... Undo takes it back in one step"), one + QLatin1String(" | ") + plain(d));
            settle(20);
        }
        fill(QStringLiteral("Say "));
        {
            Keyboard k(e);
            k.type(QStringLiteral("teh"));
            k.give(QStringLiteral("the "));
            check(plain(d) == QLatin1String("Say the "), in + QStringLiteral("a word corrected by the keyboard"), plain(d));
            k.type(QStringLiteral("don't"));
            k.give(QStringLiteral("don't "));
            settle(20);
            check(plain(d) == QStringLiteral("Say the don\u2019t ") && k.again == 0, in + QStringLiteral("a straight mark becomes a curly one, once, as with keys"), plain(d) + QStringLiteral(" %1").arg(k.again));
            k.give(QStringLiteral("-"));
            k.give(QStringLiteral("-"));
            settle(20);
            QTest::keyClicks(e, QStringLiteral(" --"));
            const QString both = plain(d).mid(int(QStringLiteral("Say the don't ").size()));
            check(both.section(QLatin1Char(' '), 0, 0) == both.section(QLatin1Char(' '), 1, 1) && both.section(QLatin1Char(' '), 0, 0).size() == 1,
                  in + QStringLiteral("... and two hyphens the same dash"), plain(d));
        }
        fill(QStringLiteral("A \U0001F600"));
        {
            Keyboard k(e);
            k.give(QStringLiteral("\U0001F3D4\uFE0F"));
            k.give(QStringLiteral("\U0001F469\u200D\U0001F680"));
            const QString all = plain(d);
            k.deleteBefore(5);
            k.deleteBefore(3);
            k.deleteBefore(2);
            check(all == QStringLiteral("A \U0001F600\U0001F3D4\uFE0F\U0001F469\u200D\U0001F680") && plain(d) == QLatin1String("A "), in + QStringLiteral("emojis come and go as a whole"), all + QLatin1String(" | ") + plain(d));
        }

        // ---- deleting
        fill(QStringLiteral("One two\nthree four"));
        {
            Keyboard k(e);
            k.mark(14, 18);
            k.write(QStringLiteral("fou"));
            k.write(QStringLiteral("fo"));
            k.write(QString());
            const QString word = plain(d);
            k.deleteBefore(1);
            k.deleteBefore(5);
            const QString line = plain(d);
            k.deleteBefore(1);
            check(word == QLatin1String("One two\nthree ") && line == QLatin1String("One two\n") && plain(d) == QLatin1String("One two") && k.cursor() == 7,
                  in + QStringLiteral("letters, words and a line break deleted"), QStringLiteral("%1 | %2 | %3, cursor %4").arg(word, line, plain(d)).arg(k.cursor()));
        }

        // ---- a selection is written over; a text from the keyboard's clipboard
        fill(QStringLiteral("Keep this away"));
        {
            Keyboard k(e);
            cursorTo(5, 9);
            k.type(QStringLiteral("th"));
            k.finish();
            check(plain(d) == QLatin1String("Keep th away"), in + QStringLiteral("a selection is written over"), plain(d));
            QStringList lines;
            for (int i = 0; i < 40; ++i)
                lines << QStringLiteral("line %1 of the \"clipboard\"").arg(i);
            fill(QStringLiteral("A"));
            k.give(lines.join(QLatin1Char('\n')));
            check(plain(d) == QLatin1Char('A') + lines.join(QLatin1Char('\n')), in + QStringLiteral("a long text comes in as it is"), plain(d).left(300));
        }

        // ---- Undo while the keyboard marks a word
        fill(QStringLiteral("Start "));
        {
            Keyboard k(e);
            k.type(QStringLiteral("house"));
            e->undo();
            const QString undone = plain(d);
            settle(30);
            check(undone == QLatin1String("Start ") && k.again == 1, in + QStringLiteral("after Undo the keyboard reads the text again"), QStringLiteral("'%1', %2").arg(undone).arg(k.again));
            k.type(QStringLiteral("tree"));
            check(plain(d) == QLatin1String("Start tree"), in + QStringLiteral("... and the next word comes in alone"), plain(d));
            e->undo();
            k.write(QStringLiteral("trees")); // (before it could read the text again)
            settle(30);
            check(!plain(d).contains(QLatin1String("treet")) && plain(d).startsWith(QLatin1String("Start")), in + QStringLiteral("... nothing is doubled"), plain(d));
        }

        // ---- a shared document
        if (!rtf) {
            fill(QStringLiteral("Shared "));
            bool held = false;
            int asked = 0;
            TextEditor::setLockGate(wp, [&](const QString &, bool) {
                asked += held ? 0 : 1;
                return held;
            });
            {
                Keyboard k(e);
                k.type(QStringLiteral("lap"));
                const QString waiting = plain(d);
                check(waiting == QLatin1String("Shared ") && asked > 0, in + QStringLiteral("a shared document is asked for before anything is written"), QStringLiteral("'%1', asked %2 times").arg(waiting).arg(asked));
                settle(30);
                k.write(QStringLiteral("t"));
                k.write(QStringLiteral("to"));
                held = true;
                TextEditor::lockResult(wp, id, true);
                settle(30);
                const QString then = plain(d);
                k.finish();
                k.mark(7, 12);
                k.write(QStringLiteral("laptop"));
                k.give(QStringLiteral("laptop "));
                check(then == QLatin1String("Shared lapto") && plain(d) == QLatin1String("Shared laptop "), in + QStringLiteral("... then every letter is there, in its order"), then + QLatin1String(" | ") + plain(d));
                // a short word and Backspace while it waits; a long text waits as well
                held = false;
                k.type(QStringLiteral("ab"));
                k.write(QStringLiteral("a"));
                const QString lines = QStringLiteral("A long text from the keyboard's clipboard. ").repeated(8);
                k.finish();
                k.give(lines);
                held = true;
                TextEditor::lockResult(wp, id, true);
                settle(30);
                check(plain(d).startsWith(QLatin1String("Shared laptop aA long text")) && plain(d).size() == 15 + lines.size(), in + QStringLiteral("... also a letter taken back and a long text"), plain(d));
            }
            TextEditor::setLockGate(wp, TextEditor::LockGate());
        }

        // ---- the keyboard lies over the lower half of the text (Android 15 and later): the line one writes in stays above it
        {
            QTextCursor c(d);
            c.select(QTextCursor::Document);
            c.insertText(QStringLiteral("A line of the text.\n").repeated(80) + QStringLiteral("The last line."));
            settle(200);
            QAbstractScrollArea *view = nullptr;
            for (QWidget *w = e->parentWidget(); w && !view; w = w->parentWidget())
                view = qobject_cast<QAbstractScrollArea *>(w);
            const int whole = view ? view->viewport()->height() : 0;
            const int top = view ? view->viewport()->mapToGlobal(QPoint(0, whole * 2 / 5)).y() : 0;
            const auto lineEnd = [&] { return e->viewport()->mapToGlobal(e->cursorRect().bottomLeft()).y(); };
            const auto lineTop = [&] { return e->viewport()->mapToGlobal(e->cursorRect().topLeft()).y(); };
            const auto inSight = [&] { return lineEnd() < top && lineTop() >= view->viewport()->mapToGlobal(QPoint(0, 0)).y(); };
            // a tap into a line of the lower half, then the keyboard comes
            view->verticalScrollBar()->setValue(0);
            QTextCursor low = e->cursorForPosition(e->viewport()->mapFromGlobal(view->viewport()->mapToGlobal(QPoint(view->viewport()->width() / 2, whole * 4 / 5))));
            QTest::mouseClick(e->viewport(), Qt::LeftButton, Qt::NoModifier, e->cursorRect(low).center());
            e->setFocus();
            settle(100);
            const bool behind = lineEnd() >= top;
            const int lines = view->verticalScrollBar()->maximum();
            mobile::setKeyboardTopForTest([top] { return top; });
            settle(150);
            check(whole > 200 && behind && inSight(), in + QStringLiteral("the keyboard opens over the line at the cursor: the line comes above it"),
                  QStringLiteral("view %1 high, keyboard at %2, line %3 to %4").arg(whole).arg(top).arg(lineTop()).arg(lineEnd()));
            // writing on, at the end of the text
            cursorTo(d->characterCount() - 1, d->characterCount() - 1);
            Keyboard k(e);
            QString hidden;
            for (int i = 0; i < 12; ++i) {
                QTest::keyClick(e, Qt::Key_Return);
                k.type(QStringLiteral("more"));
                settle(20);
                if (!inSight())
                    hidden += QStringLiteral(" %1: %2 to %3").arg(i).arg(lineTop()).arg(lineEnd());
            }
            check(hidden.isEmpty(), in + QStringLiteral("... and so does every line one writes"), QStringLiteral("keyboard at %1;%2").arg(top).arg(hidden));
            view->verticalScrollBar()->setValue(view->verticalScrollBar()->maximum());
            check(view->verticalScrollBar()->maximum() > lines, in + QStringLiteral("... the text can be moved up to its end"));
            mobile::setKeyboardTopForTest({});
            settle(150);
            check(view->viewport()->height() == whole, in + QStringLiteral("... and the text has its whole view again when the keyboard is closed"),
                  QStringLiteral("%1, %2").arg(whole).arg(view->viewport()->height()));
        }

        // ---- (Android 0.113.0) a short text: the editor is as tall as its text, and Qt has Android move the window up for a field that is lower than the
        // room above the keyboard, until its lower end is in sight. The view of the text ends at the keyboard already
        {
            mobile::installHandles(); // (tells Qt of the text's place and height, as in the program)
            fill(QStringLiteral("One line."));
            settle(200);
            QAbstractScrollArea *view = nullptr;
            for (QWidget *w = e->parentWidget(); w && !view; w = w->parentWidget())
                view = qobject_cast<QAbstractScrollArea *>(w);
            const int whole = view ? view->viewport()->height() : 0, all = e->screen()->geometry().height();
            const int top = view ? view->viewport()->mapToGlobal(QPoint(0, whole * 2 / 5)).y() : 0;
            const auto told = [] { return int(QGuiApplication::inputMethod()->inputItemRectangle().height()); };
            e->setFocus();
            mobile::setKeyboardTopForTest([top] { return top; });
            settle(150);
            for (int i = 0; i < 40 && e->height() <= view->viewport()->height() + 30; ++i)
                QTest::keyClick(e, Qt::Key_Return);
            settle(150);
            const int height = e->height(), then = told();
            check(e == QGuiApplication::focusObject() && height > view->viewport()->height() && height < all && then >= all,
                  in + QStringLiteral("a text of a few lines is a tall field for Qt while its view ends at the keyboard: the window stays"),
                  QStringLiteral("the text %1 high, its view %2, the screen %3; Qt was told %4").arg(height).arg(view->viewport()->height()).arg(all).arg(then));
            // the lower one of two editors above each other: the keyboard begins above the view of the text
            const int high = view->mapToGlobal(QPoint(0, 0)).y() - 6;
            fill(QStringLiteral("A line of the text.\n").repeated(60) + QStringLiteral("The last line."));
            mobile::setKeyboardTopForTest([high] { return high; });
            settle(200);
            const QRectF part = QGuiApplication::inputMethod()->inputItemRectangle();
            const int shown = view->viewport()->height(), from = e->mapFromGlobal(view->viewport()->mapToGlobal(QPoint(0, 0))).y();
            check(high > 60 && shown > 40 && shown < high && part.height() <= all / 3 && qAbs(part.bottom() - (from + shown)) <= 2 && part.top() >= from - 2,
                  in + QStringLiteral("a text whose view is behind the keyboard: Qt is told of as much of the view as fits above it, and the window goes up for that"),
                  QStringLiteral("keyboard at %1, the view %2 high (%3), it shows %4 to %5; Qt was told %6 to %7").arg(high).arg(shown).arg(whole).arg(from).arg(from + shown).arg(part.top()).arg(part.bottom()));
            const int line = view->viewport()->mapFromGlobal(e->viewport()->mapToGlobal(e->cursorRect().bottomLeft())).y();
            check(line <= shown && line > 0, in + QStringLiteral("... and the line at the cursor is in that part"), QStringLiteral("%1 of %2").arg(line).arg(shown));
            mobile::setKeyboardTopForTest({});
            settle(150);
            check(view->viewport()->height() == whole, in + QStringLiteral("... and the text has its whole view again when the keyboard is closed"));
            check(told() == e->height(), in + QStringLiteral("... and as tall as it is when the keyboard is closed"), QStringLiteral("%1, %2").arg(told()).arg(e->height()));
        }

        // ---- a text that may not be changed
        fillNotes();
        {
            Keyboard k(e);
            cursorTo(6, 6);
            e->setReadOnly(true);
            k.mark(4, 8);
            const bool there = pieces(d) == noted;
            k.write(QStringLiteral("wore"));
            k.give(QStringLiteral("more"));
            k.deleteBefore(2);
            check(there && pieces(d) == noted, in + QStringLiteral("a text that may not be changed stays as it is"), pieces(d));
            e->setReadOnly(false);
        }
    }

    // ================================================================ (Android 0.113.0) a window one writes in: its buttons stay above the keyboard, too
    for (const bool tall : {false, true}) {
        const QString in = tall ? QStringLiteral("a window taller than the room above the keyboard: ") : QStringLiteral("a window with a small field: ");
        QDialog dlg;
        dlg.setObjectName(QStringLiteral("smallWindow"));
        auto *rows = new QVBoxLayout(&dlg);
        auto *field = new QPlainTextEdit(&dlg);
        field->setMaximumHeight(80);
        auto *button = new QPushButton(QStringLiteral("Test"), &dlg);
        rows->addWidget(field);
        rows->addWidget(button);
        const QRect all = dlg.screen()->availableGeometry();
        const int top = all.top() + all.height() / 2;
        dlg.resize(400, tall ? all.height() * 3 / 4 : 200);
        dlg.show();
        settle(300);
        dlg.move(all.center() - QPoint(dlg.width(), dlg.height()) / 2);
        dlg.activateWindow();
        field->setFocus();
        settle(300);
        const QPoint before = dlg.pos();
        const bool behind = button->mapToGlobal(QPoint(0, button->height())).y() > top;
        mobile::setKeyboardTopForTest([top] { return top; });
        settle(300);
        const QRect frame = dlg.frameGeometry();
        const QString where = QStringLiteral("keyboard at %1; the window was at %2, %3 high, now %4 to %5").arg(top).arg(before.y()).arg(dlg.height()).arg(frame.top()).arg(frame.bottom());
        if (tall) {
            check(behind && dlg.pos() == before, in + QStringLiteral("it stays where it is"), where);
        } else {
            check(behind && frame.bottom() < top && frame.top() >= all.top() && dlg.x() == before.x(), in + QStringLiteral("the keyboard opens over its button: the window goes up above it"), where);
            dlg.resize(400, 230);
            settle(300);
            check(dlg.frameGeometry().bottom() < top, in + QStringLiteral("... also when it grows meanwhile"), QStringLiteral("%1").arg(dlg.frameGeometry().bottom()));
            const QPoint up = dlg.pos();
            int clicks = 0;
            QObject::connect(button, &QPushButton::clicked, &dlg, [&] { ++clicks; });
            QTest::mousePress(button, Qt::LeftButton);
            button->setFocus();
            mobile::setKeyboardTopForTest({});
            settle(300);
            QTest::mouseRelease(button, Qt::LeftButton);
            check(dlg.pos() == up && clicks == 1, in + QStringLiteral("a tap on the button closes the keyboard, and the button does not move away under the finger"),
                  QStringLiteral("%1 clicks, at %2, before %3").arg(clicks).arg(dlg.y()).arg(up.y()));
        }
        mobile::setKeyboardTopForTest({});
        dlg.close();
        settle(200);
    }

    // ================================================================ (Android 0.115.0) a small field in a tall window that stays where it is: Android is asked to look again (A-W14 has the real keyboard)
    {
        const QString in = QStringLiteral("a window taller than the room, a field of one line: ");
        QDialog dlg;
        dlg.setObjectName(QStringLiteral("tallWindow"));
        auto *rows = new QVBoxLayout(&dlg);
        auto *high = new QLineEdit(&dlg), *low = new QLineEdit(&dlg);
        rows->addWidget(high);
        rows->addStretch(1);
        rows->addWidget(low);
        const QRect all = dlg.screen()->availableGeometry();
        const int top = all.top() + all.height() / 2;
        dlg.resize(400, all.height() * 3 / 4);
        dlg.show();
        settle(300);
        dlg.move(all.center() - QPoint(dlg.width(), dlg.height()) / 2);
        dlg.activateWindow();
        low->setFocus();
        settle(300);
        check(!mobile::goesUpFor(low), in + QStringLiteral("nothing is over it while no keyboard is open"));
        mobile::setKeyboardTopForTest([top] { return top; });
        settle(300);
        check(mobile::goesUpFor(low) && !mobile::goesUpFor(high), in + QStringLiteral("the keyboard lies over the lower field and not over the upper one"),
              QStringLiteral("keyboard at %1, the fields end at %2 and %3").arg(top).arg(high->mapToGlobal(QPoint(0, high->height())).y()).arg(low->mapToGlobal(QPoint(0, low->height())).y()));
        mobile::setKeyboardTopForTest({});
        dlg.close();
        settle(200);
    }

    // ================================================================ (Android 0.115.0) a window whose text wraps, and that wants more than two thirds of the screen's width: Qt makes it narrower, and it gets the height for that.
    // The second one has no button, so it gets a Close row, and the room for that
    for (const bool button : {true, false}) {
        const QString in = button ? QStringLiteral("a window with a long text: ") : QStringLiteral("a window with a long text and no button: ");
        QDialog dlg;
        dlg.setObjectName(QStringLiteral("longText"));
        auto *rows = new QVBoxLayout(&dlg);
        const QRect all = dlg.screen()->geometry();
        QStringList lines; // (of 65 to 130 letters: whatever the width, one of them needs one line more when it gets less)
        for (int n = 13; n <= 26; ++n)
            lines << QStringLiteral("ship ").repeated(n).trimmed();
        QList<QLabel *> texts;
        for (int i = 0; i < 2; ++i) {
            auto *l = new QLabel(lines.mid(i * 7, 5).join(QLatin1Char('\n')), &dlg);
            QFont f = l->font();
            f.setPixelSize(qMax(8, all.width() / (button ? 50 : 100))); // (80 letters are wider than two thirds of this screen, or not)
            l->setFont(f);
            l->setWordWrap(true);
            rows->addWidget(l);
            texts << l;
        }
        if (button)
            rows->addWidget(new QDialogButtonBox(QDialogButtonBox::Close, &dlg));
        const int wanted = dlg.sizeHint().width();
        dlg.show();
        settle(300);
        bool whole = true;
        QStringList is;
        for (const QLabel *l : texts) {
            whole = whole && l->height() >= l->heightForWidth(l->width());
            is << QStringLiteral("%1 of %2").arg(l->height()).arg(l->heightForWidth(l->width()));
        }
        const QString facts = QStringLiteral("the window wanted %1 of %2 and is %3 x %4; the texts: %5").arg(wanted).arg(all.width()).arg(dlg.width()).arg(dlg.height()).arg(is.join(QStringLiteral(", ")));
        check((dlg.width() < wanted) == button && all.contains(dlg.frameGeometry()), in + (button ? QStringLiteral("(Qt makes it narrower than it wants to be)") : QStringLiteral("(it is as wide as it wants to be)")), facts);
        check(whole && dlg.findChildren<QDialogButtonBox *>().size() == 1, in + QStringLiteral("no line of it is cut off"), facts);
        dlg.close();
        settle(200);
    }

    // ================================================================ (Android 0.113.0) a field that lies behind the keyboard and is not small: a document's notes
    for (const int height : {290, 420}) {
        const QString in = QStringLiteral("a field %1 units high behind the keyboard: ").arg(height);
        QDialog dlg;
        dlg.setObjectName(QStringLiteral("lowField"));
        auto *rows = new QVBoxLayout(&dlg);
        auto *above = new QLabel(QStringLiteral("something else"), &dlg);
        above->setFixedHeight(220);
        auto *field = new QTextEdit(&dlg);
        field->setFixedHeight(height);
        rows->addWidget(above);
        rows->addWidget(field);
        dlg.show();
        dlg.activateWindow();
        field->setFocus();
        settle(300);
        const int from = field->mapToGlobal(QPoint(0, 0)).y(), top = from - 10, whole = field->viewport()->height();
        for (int i = 0; i < 30; ++i)
            field->insertPlainText(QStringLiteral("A line\n"));
        field->ensureCursorVisible();
        mobile::setKeyboardTopForTest([top] { return top; });
        settle(300);
        const QRectF part = QGuiApplication::inputMethod()->inputItemRectangle();
        const int shown = field->viewport()->height();
        const QString where = QStringLiteral("keyboard at %1; the field from %2, its view %3 high, before %4; Qt was told %5 to %6").arg(top).arg(from).arg(shown).arg(whole).arg(part.top()).arg(part.bottom());
        check(field == QGuiApplication::focusObject() && top > 200 && shown < top && (shown == whole) == (height < top - 6), in + QStringLiteral("it shows as much as fits above the keyboard"), where);
        check(part.height() <= dlg.screen()->geometry().height() * 3 / 5 && part.height() > 100 && qAbs(part.bottom() - shown) <= 4, in + QStringLiteral("... and Qt is told of that part, so that the window goes up for it"), where);
        check(field->viewport()->rect().contains(field->cursorRect().center()), in + QStringLiteral("... with the line at the cursor"));
        mobile::setKeyboardTopForTest({});
        settle(200);
        check(field->viewport()->height() == whole, in + QStringLiteral("... and it is whole again when the keyboard is closed"));
        dlg.close();
        settle(200);
    }

    // ================================================================ (Android 0.113.0) ... and one that is taller, but whose page scrolls, gets less tall for it
    {
        const QString in = QStringLiteral("a tall window with a page that scrolls: ");
        QDialog dlg;
        dlg.setObjectName(QStringLiteral("scrollingWindow"));
        dlg.setProperty("qbShrinks", true);
        auto *rows = new QVBoxLayout(&dlg);
        auto *scroll = new QScrollArea(&dlg);
        auto *page = new QWidget(scroll);
        auto *inside = new QVBoxLayout(page);
        const QRect all = dlg.screen()->availableGeometry();
        const int top = all.top() + all.height() / 2;
        auto *much = new QLabel(QStringLiteral("a page"), page);
        much->setMinimumHeight(all.height() * 5 / 8);
        auto *field = new QLineEdit(page);
        inside->addWidget(much);
        inside->addWidget(field);
        scroll->setWidgetResizable(true);
        scroll->setWidget(page);
        auto *button = new QPushButton(QStringLiteral("Test"), &dlg);
        rows->addWidget(scroll);
        rows->addWidget(button);
        dlg.resize(400, all.height() * 3 / 4);
        dlg.show();
        settle(300);
        dlg.move(all.center() - QPoint(dlg.width(), dlg.height()) / 2);
        dlg.activateWindow();
        field->setFocus();
        settle(300);
        const QSize full = dlg.size();
        const auto bottomOf = [](QWidget *w) { return w->mapToGlobal(QPoint(0, w->height())).y(); };
        const bool behind = bottomOf(button) > top;
        mobile::setKeyboardTopForTest([top] { return top; });
        settle(400);
        const QString where = QStringLiteral("keyboard at %1, the window from %2 to %3, the field ends at %4").arg(top).arg(dlg.frameGeometry().top()).arg(dlg.frameGeometry().bottom()).arg(bottomOf(field));
        check(behind && dlg.frameGeometry().bottom() < top && dlg.frameGeometry().top() >= all.top(), in + QStringLiteral("it stands above the keyboard with its button"), where);
        check(field->visibleRegion().boundingRect().height() == field->height() && bottomOf(field) <= top, in + QStringLiteral("... and its field is in sight"), where);
        QTest::mousePress(button, Qt::LeftButton);
        button->setFocus();
        mobile::setKeyboardTopForTest({});
        const QPoint at = button->mapToGlobal(QPoint());
        settle(300);
        check(button->mapToGlobal(QPoint()) == at, in + QStringLiteral("a tap on the button closes the keyboard, and the button stays under the finger"));
        QTest::mouseRelease(button, Qt::LeftButton);
        for (int i = 0; i < 30 && dlg.size() != full; ++i)
            settle(100);
        check(dlg.size() == full && all.contains(dlg.frameGeometry()), in + QStringLiteral("a moment later it is as tall as before"), QStringLiteral("%1, before %2").arg(dlg.height()).arg(full.height()));
        dlg.close();
        settle(200);
    }

    // ================================================================ other fields, and random rounds against a text of Android's own kind
    as.smartQuotes = as.smartDashes = false;
    const int rounds = argc > 2 ? QByteArray(argv[2]).toInt() : 200;
    for (const int kind : {0, 1, 2, 3}) {
        const QString in = kind == 0   ? QStringLiteral("a field with formats: ")
                           : kind == 1 ? QStringLiteral("a plain field: ")
                           : kind == 2 ? QStringLiteral("a note of a mind map: ")
                                       : QStringLiteral("a field of one line: ");
        QGraphicsScene scene;
        std::unique_ptr<QWidget> field;
        QTextDocument *d = nullptr;
        QLineEdit *line = nullptr;
        std::function<void(int)> cursorTo;
        const auto at = [](QTextCursor c, int position) {
            c.setPosition(position);
            return c;
        };
        if (kind == 0) {
            auto *t = new QTextEdit;
            field.reset(t);
            d = t->document();
            cursorTo = [=](int p) { t->setTextCursor(at(t->textCursor(), p)); };
        } else if (kind == 1) {
            auto *t = new QPlainTextEdit;
            field.reset(t);
            d = t->document();
            cursorTo = [=](int p) { t->setTextCursor(at(t->textCursor(), p)); };
        } else if (kind == 3) {
            line = new QLineEdit;
            field.reset(line);
            cursorTo = [=](int p) { line->setCursorPosition(p); };
        } else {
            auto *note = new NoteTextItem(QStringLiteral("x"));
            scene.addItem(note);
            note->setTextInteractionFlags(Qt::TextEditorInteraction);
            field.reset(new QGraphicsView(&scene));
            d = note->document();
            cursorTo = [=](int p) { note->setTextCursor(at(note->textCursor(), p)); };
        }
        field->resize(500, line ? 300 : 800);
        field->show();
        field->activateWindow();
        field->setFocus();
        settle(100);
        if (kind == 2)
            scene.items().constFirst()->setFocus();
        if (line) {
            // a search that looks while one writes, a title that is taken over when the field is left
            Keyboard k(line);
            QStringList seen;
            const auto edited = QObject::connect(line, &QLineEdit::textEdited, [&](const QString &now) { seen << now; });
            k.type(QStringLiteral("moon"));
            QObject::disconnect(edited);
            check(seen == QStringList{QStringLiteral("m"), QStringLiteral("mo"), QStringLiteral("moo"), QStringLiteral("moon")} && line->text() == QLatin1String("moon"),
                  in + QStringLiteral("each letter counts at once"), seen.join(QLatin1String(" | ")) + QLatin1String("; ") + line->text());
            k.finish();
            line->setEchoMode(QLineEdit::Password); // (Qt's own way)
            k.give(QStringLiteral("light"));
            check(line->text() == QLatin1String("moonlight"), in + QStringLiteral("a password comes in as before"), line->text());
            line->setEchoMode(QLineEdit::Normal);
        }
        if (line) {
            // a list that opens while one writes (the quick search): the keys go through it, as those of a keyboard
            QCompleter list(QStringList{QStringLiteral("lantern"), QStringLiteral("lighthouse"), QStringLiteral("lightning")});
            line->setCompleter(&list);
            line->clear();
            Keyboard k(line);
            k.type(QStringLiteral("li"));
            settle(50);
            const bool open = list.popup()->isVisible();
            k.write(QStringLiteral("lig"));
            const QString typed = line->text();
            QTest::keyClick(list.popup(), Qt::Key_Down);
            QTest::keyClick(list.popup(), Qt::Key_Return);
            settle(50);
            check(open && typed == QLatin1String("lig") && line->text() == QLatin1String("lighthouse") && !list.popup()->isVisible(),
                  in + QStringLiteral("a list opens while one writes, and its line is taken"), QStringLiteral("%1, '%2', '%3'").arg(open).arg(typed, line->text()));
            line->setCompleter(nullptr);
        }
        if (!line) {
            // a tall field, and a keyboard over its lower half
            auto *view = static_cast<QAbstractScrollArea *>(field.get());
            const int whole = view->viewport()->height(), top = view->viewport()->mapToGlobal(QPoint(0, 0)).y() + 120;
            QTextCursor c(d);
            c.insertText(QStringLiteral("A line\n").repeated(60));
            cursorTo(d->characterCount() - 1);
            settle(50);
            const auto lineEnd = [&] {
                QWidget *w = field.get();
                const QRect r = w->inputMethodQuery(Qt::ImCursorRectangle).toRect();
                return w->mapToGlobal(r.bottomLeft()).y();
            };
            const int before = lineEnd();
            mobile::setKeyboardTopForTest([top] { return top; });
            settle(150);
            const int now = lineEnd(), height = view->viewport()->height();
            mobile::setKeyboardTopForTest({});
            settle(150);
            check(field->height() > top && before >= top && now < top && height < whole, in + QStringLiteral("the line at the cursor stays above the keyboard"),
                  QStringLiteral("field %1 high, keyboard at %2, the line ended at %3, then at %4; view %5, %6").arg(field->height()).arg(top).arg(before).arg(now).arg(whole).arg(height));
            check(view->viewport()->height() == whole, in + QStringLiteral("... and the field is whole again"));
        }
        const auto is = [&] { return line ? line->text() : plain(d); };
        QString wrong;
        int changes = 0;
        for (int seed = 1; seed <= rounds && wrong.isEmpty(); ++seed) {
            QRandomGenerator random(quint32(seed * 7 + kind));
            QString text = line ? QStringLiteral("The first words here and more of them") : QStringLiteral("The first words here\nand a second line");
            if (line) {
                line->setText(text);
            } else {
                QTextCursor c(d);
                c.select(QTextCursor::Document);
                c.insertText(text);
            }
            int cursor = int(text.size());
            cursorTo(cursor);
            Keyboard k(field.get());
            QString word, did;
            int start = -1; // the marked word, in the text as Android's own fields have it
            const auto put = [&](const QString &with) {
                if (start < 0)
                    start = cursor;
                text.replace(start, word.size(), with);
                word = with;
                cursor = start + int(with.size());
            };
            const auto done = [&] {
                word.clear();
                start = -1;
            };
            for (int step = 0; step < 30 && wrong.isEmpty(); ++step) {
                const int what = random.bounded(10);
                if (what < 4) { // a letter more
                    const QString more = word + QChar(QLatin1Char(char('a' + random.bounded(26))));
                    did += QStringLiteral(" write '%1'").arg(more);
                    k.write(more);
                    put(more);
                } else if (what == 4 && !word.isEmpty()) { // a letter less
                    const QString less = word.left(word.size() - 1);
                    did += QStringLiteral(" write '%1'").arg(less);
                    k.write(less);
                    put(less);
                    if (less.isEmpty())
                        done();
                } else if (what == 5) { // the word, or another one, and a space
                    const QString whole = (random.bounded(3) || word.isEmpty() ? word : QStringLiteral("other")) + QLatin1Char(' ');
                    did += QStringLiteral(" give '%1'").arg(whole);
                    k.give(whole);
                    put(whole);
                    done();
                } else if (what == 6) { // a tap elsewhere, and the word there is marked
                    did += QStringLiteral(" finish");
                    k.finish();
                    done();
                    cursor = random.bounded(int(text.size()) + 1);
                    cursorTo(cursor);
                    int a = cursor, b = cursor;
                    while (a > 0 && text.at(a - 1).isLetter())
                        --a;
                    while (b < text.size() && text.at(b).isLetter())
                        ++b;
                    did += QStringLiteral(", cursor %1").arg(cursor);
                    if (a < b) {
                        did += QStringLiteral(" mark %1 to %2").arg(a).arg(b);
                        k.mark(a, b);
                        start = a;
                        word = text.mid(a, b - a);
                    }
                } else if (what == 7 && word.isEmpty()) { // letters before the cursor go
                    const int n = qMin(cursor, 1 + random.bounded(4));
                    if (n > 0) {
                        did += QStringLiteral(" delete %1").arg(n);
                        k.deleteBefore(n);
                        cursor -= n;
                        text.remove(cursor, n);
                    }
                } else if (what == 8 && !word.isEmpty()) { // the cursor moves within the word
                    cursor = start + random.bounded(int(word.size()) + 1);
                    did += QStringLiteral(" cursor %1").arg(cursor);
                    k.select(cursor, cursor);
                } else if (what == 9 && !line) { // a new line
                    did += QStringLiteral(" finish, new line");
                    k.finish();
                    done();
                    k.give(QStringLiteral("\n"));
                    text.insert(cursor++, QLatin1Char('\n'));
                }
                ++changes;
                if (is() != text || k.cursor() != cursor || k.again > 0)
                    wrong = QStringLiteral("round %1:%2\n      is '%3' cursor %4, should be '%5' cursor %6, read again %7").arg(seed).arg(did, is()).arg(k.cursor()).arg(text).arg(cursor).arg(k.again);
            }
        }
        check(wrong.isEmpty(), in + QStringLiteral("random writing, marking, deleting and moving gives the text a field of Android's own would have (%1 steps)").arg(changes), wrong);
    }

    // ================================================================ the menus under a pen and a mouse
    // (A-P24 and A-P01 of 2026-12-30, A-X07 before: a submenu closed just before the tap, or the next entry's came in its place and took the tap)
    mobile::installTouch();
    // the first menu right after a window has opened stays open (runs 52873976398 and 52882424120: the first of all did not come; run 52887270230: all came)
    QStringList went, came;
    static QtMessageHandler usual = nullptr;
    usual = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &c, const QString &text) { // (what Qt says of its windows' surfaces)
        if (qstrcmp(c.category, "qt.qpa.window") == 0)
            SurfaceLog::add(text);
        else if (usual)
            usual(type, c, text);
    });
    QLoggingCategory::setFilterRules(QStringLiteral("qt.qpa.window.debug=true"));
    for (int i = 0; i < 8; ++i) {
        SurfaceLog::take();
        QWidget under;
        under.resize(1100, 700);
        under.show();
        QTest::qWaitFor([&] { return under.windowHandle() && under.windowHandle()->isExposed(); }, 3000);
        settle(i % 2 ? 20 : 200); // (the very first one as in the runs where it was hidden)
        const QPoint place = under.mapToGlobal(QPoint(150, 120));
        MenuHand m(&under);
        m.point(place, QEvent::MouseButtonPress, true);
        m.point(place, QEvent::MouseButtonRelease, true);
        if (!m.open(place, 1, true))
            went << QStringLiteral("window %1: %2").arg(i + 1).arg(m.how);
        came << QString::number(m.cameAfter);
        m.close();
    }
    QLoggingCategory::setFilterRules(QString());
    qInstallMessageHandler(usual);
    std::printf("      the menus came after (ms): %s\n", qPrintable(came.join(QStringLiteral(", "))));
    check(went.isEmpty(), QStringLiteral("the first menu right after a window has opened stays, and its submenu opens"), went.join(QStringLiteral("\n      ")));
    {
        QWidget under;
        under.resize(1100, 700);
        under.show();
        QTest::qWaitFor([&] { return under.windowHandle() && under.windowHandle()->isExposed(); }, 3000);
        settle(200);
        menusUnderAPointer(&under, under.mapToGlobal(QPoint(150, 120)));
    }

    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
