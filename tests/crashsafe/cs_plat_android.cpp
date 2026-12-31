// The system test's platform layer on Android (Android 0.106.0, item 343): the window, key and pointer functions of cs_plat.h,
// which xdotool, import and sender.py give on Linux and Windows' own calls on Windows. A tablet app reaches a program in a second
// process of its own (tests/android/childrun.h) through that program's driver (driver.cpp, part of the test app, started in every
// such program: tests/android/st_android.cpp); keys go through Android's own input path, into the window in front, as a writer's
// keyboard does, and the pointer's events to the views of the window in front (Android 0.109.0: Android 16 refuses the app's
// injected pointer events; tests/android/java/TestInput.java). Compiled into the tablet's test app only.
#include "cs_plat.h"

#include "cs.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QInputMethod>
#include <QJniEnvironment>
#include <QJniObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QPixmap>
#include <QPoint>
#include <QRegularExpression>
#include <QScreen>
#include <QThread>
#include <QWindow>
#include <QtMath>
#include <QtCore/qcoreapplication_platform.h>
#include <private/qguiapplication_p.h>
#include <qpa/qplatforminputcontext.h>
#include <qpa/qplatformintegration.h>

#include <algorithm>

#include "childrun.h"

namespace cs {
namespace plat {
namespace droid {

namespace {

// a question to the driver of the program `pid` (its socket qbdrv-<pid>); {} when it does not answer
QJsonObject driverCall(qint64 pid, const QJsonObject &q, int ms = 15000)
{
    QLocalSocket s;
    s.connectToServer(QStringLiteral("qbdrv-%1").arg(pid));
    if (!s.waitForConnected(3000))
        return {};
    s.write(QJsonDocument(q).toJson(QJsonDocument::Compact) + '\n');
    s.flush();
    QElapsedTimer t;
    t.start();
    while (!s.canReadLine() && t.elapsed() < ms && s.state() == QLocalSocket::ConnectedState)
        s.waitForReadyRead(100);
    return s.canReadLine() ? QJsonDocument::fromJson(s.readLine()).object() : QJsonObject();
}

QString titleOf(const QJsonObject &w) { return w.value(QStringLiteral("title")).toString().replace(QStringLiteral("[*]"), QString()); }

QJsonArray windowsOf(qint64 pid) { return driverCall(pid, {{"op", "windows"}}).value(QStringLiteral("windows")).toArray(); }

// the program's window in front of the app's others (Android gives its keys and its pointer to the window in front)
void toFront(qint64 pid)
{
    if (driverCall(pid, {{"op", "front"}}).value(QStringLiteral("ok")).toBool())
        settle(600);
}

QJniObject javaStrings(const QStringList &l)
{
    QJniEnvironment env;
    jobjectArray a = env->NewObjectArray(jsize(l.size()), env.findClass("java/lang/String"), nullptr);
    for (int i = 0; i < l.size(); ++i) {
        const QJniObject s = QJniObject::fromString(l.at(i));
        env->SetObjectArrayElement(a, jsize(i), s.object<jstring>());
    }
    return QJniObject::fromLocalRef(a);
}

// the newest second process that is running (the program a case started last), or 0
qint64 newestChild()
{
    qint64 best = 0;
    QDateTime when;
    const QString ctl = QString::fromStdString(qbchild::controlDir());
    for (int n = 1; n <= 5; ++n) {
        const QFileInfo fi(ctl + QStringLiteral("/child-%1/pid").arg(n));
        const qint64 pid = readText(fi.absoluteFilePath()).trimmed().toLongLong();
        if (pid > 0 && alive(pid) && (!best || fi.lastModified() > when)) {
            best = pid;
            when = fi.lastModified();
        }
    }
    return best;
}

constexpr const char *kInput = "io/github/shelin_boop/quillbinder/TestInput";

// (Android 0.109.0) the running programs of the case, the newest first (not a sub-run itself, which is in a slot too)
QList<qint64> children()
{
    QList<std::pair<QDateTime, qint64>> l;
    const QString ctl = QString::fromStdString(qbchild::controlDir());
    for (int n = 1; n <= 5; ++n) {
        const QFileInfo fi(ctl + QStringLiteral("/child-%1/pid").arg(n));
        const qint64 pid = readText(fi.absoluteFilePath()).trimmed().toLongLong();
        if (pid > 0 && pid != QCoreApplication::applicationPid() && alive(pid))
            l.append({fi.lastModified(), pid});
    }
    std::sort(l.begin(), l.end(), [](const auto &x, const auto &y) { return x.first > y.first; });
    QList<qint64> out;
    for (const auto &p : l)
        out << p.second;
    return out;
}

// (Android 0.109.0) where keys and the pointer go: the program whose window has the focus (a second process, whose driver sends them
// from inside it: Android 16 refuses the app's own injection into another process's window, the full runs of 2026-12-19), else 0
// for this app's own window when it has the focus; with no window that has it (Android's launcher holds it for a moment after a
// start), the newest program, as the newest window is the one shown
qint64 g_focused = 0;   // the program the case brought to the front last (focusMainWindow)

qint64 programInFront()
{
    // (a window that was just brought to the front gets the focus a moment later: up to 3 s are waited for one that has it; then
    // the program the case brought to the front last, else the newest: S-Y04's words of the full run of 2026-12-20 went elsewhere)
    QElapsedTimer t;
    t.start();
    QList<qint64> programs;
    do {
        programs = children();
        for (qint64 pid : programs)
            if (driverCall(pid, {{"op", "inFront"}}, 5000).value(QStringLiteral("front")).toBool())
                return pid;
        const QJniObject activity(QNativeInterface::QAndroidApplication::context());
        if (programs.isEmpty() || QJniObject::callStaticMethod<jboolean>(kInput, "inFront", "(Landroid/app/Activity;)Z", activity.object()))
            return 0;
        settle(150);
    } while (t.elapsed() < 3000);
    return programs.contains(g_focused) ? g_focused : programs.first();
}

// TestInput's own window: this app's activity (a key Android refuses goes to its views)
void inputToOwnWindow()
{
    const QJniObject activity(QNativeInterface::QAndroidApplication::context());
    QJniObject::callStaticMethod<void>(kInput, "setActivity", "(Landroid/app/Activity;)V", activity.object());
}

} // namespace

QStringList windowNames(qint64 pid)
{
    QStringList l;
    for (const QJsonValue &v : windowsOf(pid))
        l << titleOf(v.toObject());
    return l;
}

bool focusWindowTitled(qint64 pid, const QString &part)
{
    toFront(pid);
    return driverCall(pid, {{"op", "activate"}, {"title", part}}).value(QStringLiteral("ok")).toBool();
}

bool returnToWindowTitled(qint64 pid, const QString &part)
{
    return driverCall(pid, {{"op", "activate"}, {"title", part}, {"keys", "Return"}}).value(QStringLiteral("ok")).toBool();
}

QString findWindow(qint64 pid, const QString &titleRegex)
{
    const QRegularExpression re(titleRegex);
    for (const QJsonValue &v : windowsOf(pid))
        if (re.match(titleOf(v.toObject())).hasMatch())
            return QStringLiteral("%1|%2").arg(pid).arg(titleOf(v.toObject()));
    return QString();
}

void focusWindow(const QString &id)
{
    const int bar = id.indexOf(QLatin1Char('|'));
    if (bar > 0)
        focusWindowTitled(id.left(bar).toLongLong(), id.mid(bar + 1));
}

bool focusMainWindow(qint64 pid)
{
    // the main window in front, its editor with the focus and the cursor at the end: what the click into its middle and ctrl+End do
    // on Linux (the pointer's click itself is not made: on a tablet it could land on a bar the program shows over the text)
    toFront(pid);
    g_focused = pid;   // (plat::focusMainWindow gives the program's own process number)
    const bool ok = driverCall(pid, {{"op", "focusEditor"}, {"end", true}}).value(QStringLiteral("ok")).toBool();
    settle(400);
    return ok;
}

// (Android 0.109.0) a ticket of TestInput (keys, a key, the pointer's steps) waited for with this process's event loop running: in
// this app (pid 0) or in a second process through its driver, whose event loop runs meanwhile too; true when it all went through
// (keys: at most 30 s, the case's log says when they did not go through in that time; a pointer's steps, which can hold pauses of
// their own: 180 s)
bool waitTicket(qint64 pid, int ticket, int limitMs = 180000)
{
    if (ticket <= 0) {
        note(QStringLiteral("input: no ticket from %1").arg(pid ? QStringLiteral("the process %1").arg(pid) : QStringLiteral("this app")));
        return false;
    }
    QElapsedTimer t;
    t.start();
    int state = 0;
    while (t.elapsed() < limitMs) {
        state = pid ? driverCall(pid, {{"op", "pointerState"}, {"ticket", ticket}}).value(QStringLiteral("state")).toInt()
                    : int(QJniObject::callStaticMethod<jint>(kInput, "pointerState", "(I)I", jint(ticket)));
        if (state != 0)
            break;
        settle(pid ? 30 : 20);
    }
    if (state != 1)
        note(QStringLiteral("input: ticket %1 %2 after %3 s").arg(ticket).arg(state == 0 ? QStringLiteral("not done") : QStringLiteral("failed")).arg(t.elapsed() / 1000));
    return state == 1;
}

void pressKeys(const QStringList &chords)
{
    // (Android 0.109.0) from the process whose window is in front (programInFront)
    if (const qint64 pid = programInFront())
        waitTicket(pid, driverCall(pid, {{"op", "keys"}, {"chords", QJsonArray::fromStringList(chords)}}).value(QStringLiteral("ticket")).toInt(), 30000);
    else {
        inputToOwnWindow();
        waitTicket(0, QJniObject::callStaticMethod<jint>(kInput, "keysStart", "([Ljava/lang/String;)I", javaStrings(chords).object<jobjectArray>()), 30000);
    }
    settle(150);
}

bool key(int androidCode, bool down)
{
    if (const qint64 pid = programInFront())
        return waitTicket(pid, driverCall(pid, {{"op", "keyEvent"}, {"code", androidCode}, {"down", down}}).value(QStringLiteral("ticket")).toInt(), 30000);
    inputToOwnWindow();
    return waitTicket(0, QJniObject::callStaticMethod<jint>(kInput, "keyStart", "(IZ)I", jint(androidCode), jboolean(down)), 30000);
}

void screenshot(const QString &file)
{
    // the program in front (its window as Qt draws it); without one the app's own screen
    if (const qint64 pid = newestChild())
        if (driverCall(pid, {{"op", "grab"}, {"file", file}}).value(QStringLiteral("ok")).toBool())
            return;
    if (QScreen *s = QGuiApplication::primaryScreen())
        s->grabWindow(0).save(file);
}

// (Android 0.109.0) where the pointer's steps go. Android 16 refuses the app's injected pointer events (TestInput.java), so the steps
// are given to the views of the window in front, in the process that shows it: a program the case started (a second process: its
// driver starts them there, driver.cpp "pointer") or this app's own window.
namespace {

// the steps into this app's own window, or a second process's through its driver, the event loops running meanwhile
bool pointerHere(const QStringList &steps)
{
    const QJniObject activity(QNativeInterface::QAndroidApplication::context());
    return waitTicket(0, QJniObject::callStaticMethod<jint>(kInput, "pointerStart", "(Landroid/app/Activity;[Ljava/lang/String;)I",
                                                            activity.object(), javaStrings(steps).object<jobjectArray>()));
}

bool pointerThere(qint64 pid, const QStringList &steps)
{
    return waitTicket(pid, driverCall(pid, {{"op", "pointer"}, {"steps", QJsonArray::fromStringList(steps)}}).value(QStringLiteral("ticket")).toInt());
}

} // namespace

bool mouse(const QStringList &steps)
{
    const qint64 pid = programInFront();
    const bool ok = pid ? pointerThere(pid, steps) : pointerHere(steps);
    settle(250);
    if (!ok)   // (the reason is in Android's log, "test pointer: ..." or "test mouse: ...", which the script keeps in children-log.txt)
        note(QStringLiteral("the pointer's steps did not all reach the window: %1").arg(steps.join(QLatin1String(" | ")).left(300)));
    return ok;
}

// While the program's thread waits for Android's, Android's may be waiting for the program's: the on-screen keyboard asks Qt for the text at the
// cursor, and Qt answers in the program's thread. Both stood still until the four seconds were over, and the window's place was the old one
// (A-W14, 2026-12-31). So the keyboard's questions, and nothing else, are answered here while the answer is on its way.
QString windowFacts()
{
    constexpr auto kTest = "io/github/shelin_boop/quillbinder/TestWindow";
    const QJniObject activity(QNativeInterface::QAndroidApplication::context());
    QJniObject::callStaticMethod<void>(kTest, "factsStart", "(Landroid/app/Activity;)V", activity.object());
    const QPlatformIntegration *platform = QGuiApplicationPrivate::platformIntegration();
    QObject *keyboard = platform ? platform->inputContext() : nullptr;
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 4000) {
        if (const QString now = QJniObject::callStaticObjectMethod(kTest, "factsNow", "()Ljava/lang/String;").toString(); !now.isEmpty())
            return now;
        if (keyboard)
            QCoreApplication::sendPostedEvents(keyboard, QEvent::MetaCall);
        QThread::msleep(2);
    }
    return QStringLiteral("error: no answer from Android's UI thread");
}

namespace {
// (Android 0.109.0) where Qt's coordinates start on the screen, in pixels: Qt's view of the largest shown window (TestWindow.java)
// less that window's place in Qt's coordinates. The cases' points are Qt's, and Qt's coordinates start below Android's status bar:
// a point aimed by them alone landed the bar's height too high (U-30's press 24 px above the message line, the full run of
// 2026-12-20). Kept from the last time this process's window was shown (a second program's window lies the same way).
QPoint qtOriginOnScreen()
{
    static QPoint known;
    QWindow *main = nullptr;
    const auto area = [](const QWindow *w) { return qint64(w->width()) * w->height(); };
    for (QWindow *t : QGuiApplication::topLevelWindows())
        if (t->isVisible() && (t->type() == Qt::Window || t->type() == Qt::Dialog) && (!main || area(t) > area(main)))
            main = t;
    if (!main)
        return known;
    const QString raw = windowFacts();
    const QStringList p = raw.split(QLatin1Char(' '));
    if (raw.startsWith(QLatin1String("error")) || p.size() < 18 || p.at(14).toInt() <= 0)
        return known;
    const qreal r = main->devicePixelRatio();
    known = QPoint(p.at(12).toInt() - qRound(main->x() * r), p.at(13).toInt() - qRound(main->y() * r));
    return known;
}
} // namespace

QPoint onScreen(QWidget *of, const QPoint &global)
{
    const qreal r = of->devicePixelRatioF();
    return qtOriginOnScreen() + QPoint(qRound(global.x() * r), qRound(global.y() * r));
}

int keyboardEdge(QWidget *of)
{
    const qreal r = of->devicePixelRatioF();
    const int edge = qRound(of->screen()->geometry().height() * r - QGuiApplication::inputMethod()->keyboardRectangle().height());
    return qFloor((edge - qtOriginOnScreen().y()) / r);
}

bool dragMouse(const QPoint &a, const QPoint &b)
{
    // the same movements as xdotool's on Linux; the screen's pixels are Qt's device-independent ones times the screen's ratio, from
    // where Qt's coordinates start
    const qreal r = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0;
    const QPoint o = qtOriginOnScreen();
    const auto at = [r, o](const QPoint &p) { return QStringLiteral("move %1 %2").arg(o.x() + qRound(p.x() * r)).arg(o.y() + qRound(p.y() * r)); };
    const QPoint mid = (a + b) / 2;
    return mouse({at(a), QStringLiteral("sleep 200"), QStringLiteral("down 1"), QStringLiteral("sleep 200"), at(a + QPoint(12, 12)),
                  QStringLiteral("sleep 300"), at(mid), QStringLiteral("sleep 300"), at(b), QStringLiteral("sleep 400"), QStringLiteral("up 1"),
                  QStringLiteral("sleep 200")});
}

bool mouseScript(const QStringList &args)
{
    // xdotool's words: mousemove x y, sleep s, click n, mousedown n, mouseup n (4, 5: the wheel up and down)
    const qreal r = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0;
    const QPoint o = qtOriginOnScreen();
    QStringList steps;
    for (int i = 0; i < args.size(); ++i) {
        const QString w = args.at(i);
        if (w == QLatin1String("mousemove") && i + 2 < args.size()) {
            steps << QStringLiteral("move %1 %2").arg(o.x() + qRound(args.at(i + 1).toDouble() * r)).arg(o.y() + qRound(args.at(i + 2).toDouble() * r));
            i += 2;
        } else if (w == QLatin1String("sleep") && i + 1 < args.size()) {
            steps << QStringLiteral("sleep %1").arg(qRound(args.at(++i).toDouble() * 1000));
        } else if ((w == QLatin1String("click") || w == QLatin1String("mousedown") || w == QLatin1String("mouseup")) && i + 1 < args.size()) {
            const int b = args.at(++i).toInt();
            if (b == 4 || b == 5)
                steps << QStringLiteral("scroll %1").arg(b == 4 ? 1 : -1);
            else
                steps << QStringLiteral("%1 %2").arg(w == QLatin1String("click") ? QStringLiteral("click") : w == QLatin1String("mousedown") ? QStringLiteral("down") : QStringLiteral("up")).arg(b);
        }
    }
    return mouse(steps);
}

// the typing gate's sender (sender.py on Linux): TestInput.startSender. (Android 0.109.0) in the process whose window is in front
// (programInFront: a second process's own sender, through its driver), so that its keys reach that window
namespace {
qint64 g_senderIn = 0;   // the second process the sender runs in (0: this app)
}

bool startSender(const QString &textFile, const QString &logFile, const QString &stopFile, const QString &profile, int seconds, quint32 seed,
                 int burst, double startDelay)
{
    g_senderIn = programInFront();
    if (g_senderIn)
        return driverCall(g_senderIn, {{"op", "startSender"}, {"text", textFile}, {"log", logFile}, {"stop", stopFile}, {"profile", profile},
                                       {"seconds", seconds}, {"seed", double(seed)}, {"burst", burst}, {"startDelay", startDelay}})
            .value(QStringLiteral("ok")).toBool();
    inputToOwnWindow();
    return QJniObject::callStaticMethod<jboolean>("io/github/shelin_boop/quillbinder/TestInput", "startSender",
                                                  "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;IJID)Z",
                                                  QJniObject::fromString(textFile).object<jstring>(), QJniObject::fromString(logFile).object<jstring>(),
                                                  QJniObject::fromString(stopFile).object<jstring>(), QJniObject::fromString(profile).object<jstring>(),
                                                  jint(seconds), jlong(seed), jint(burst), jdouble(startDelay));
}

bool senderRunning()
{
    if (g_senderIn)   // (a program that ended took its sender with it)
        return alive(g_senderIn) && driverCall(g_senderIn, {{"op", "senderRunning"}}).value(QStringLiteral("running")).toBool();
    return QJniObject::callStaticMethod<jboolean>("io/github/shelin_boop/quillbinder/TestInput", "senderRunning", "()Z");
}

void stopSender()
{
    if (g_senderIn) {
        if (alive(g_senderIn))
            driverCall(g_senderIn, {{"op", "stopSender"}});
        g_senderIn = 0;
        return;
    }
    QJniObject::callStaticMethod<void>("io/github/shelin_boop/quillbinder/TestInput", "stopSender", "()V");
}

} // namespace droid
} // namespace plat
} // namespace cs
