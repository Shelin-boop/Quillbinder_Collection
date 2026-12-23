// Quillbinder: a window that the program opened is on the screen (see Mobile.h, seeThatItShows). Android 0.109.2.
#include "android/Mobile.h"

#include <QApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QMetaObject>
#include <QTimer>
#include <QWidget>
#include <QWindow>
#include <qpa/qplatformwindow.h>

namespace qb {
namespace mobile {

namespace {
constexpr auto kLooks = "io/github/shelin_boop/quillbinder/WindowOnScreen";
constexpr int kSoon = 250, kLater = 1500; // (ms after it was opened: the first is hardly noticed, the second is for a busy tablet)
constexpr int kNext = 150; // (ms until the next look at a window that was not on the screen)

QWindow *shownWindow(const QWidget *w)
{
    QWindow *window = w->windowHandle();
    return w->isVisible() && window && window->isVisible() && window->handle() ? window : nullptr;
}

// (Qt's window id on Android is the view itself)
QJniObject viewOf(QWindow *window) { return QJniObject(reinterpret_cast<jobject>(window->winId())); }

void look(QWidget *w, int time)
{
    QWindow *window = shownWindow(w);
    const QJniObject view = window ? viewOf(window) : QJniObject();
    if (!view.isValid())
        return;
    const QString name = w->objectName().isEmpty() ? QString::fromLatin1(w->metaObject()->className()) : w->objectName();
    QJniObject::callStaticMethod<void>(kLooks, "look", "(Landroid/view/View;Ljava/lang/String;ZI)V", view.object(), QJniObject::fromString(name).object<jstring>(),
                                       jboolean(QGuiApplication::topLevelAt(window->geometry().center()) == window), jint(time));
}

void lookAgain(int viewId, int time, bool steppedIn)
{
    const QWidgetList all = QApplication::topLevelWidgets();
    for (QWidget *w : all) {
        QWindow *window = shownWindow(w);
        if (!window || viewOf(window).callMethod<jint>("getId") != viewId)
            continue;
        if (steppedIn) {
            // Its place and that it is shown, once more: Qt posts both to the view with every call of this, also when nothing has changed.
            window->handle()->setGeometry(window->handle()->geometry());
            // A view that was given its size back shows its last picture, drawn for the wrong size and stretched, and Qt doesn't know that (A-W08).
            // (More than once: the first picture may still go into a buffer of the wrong size.)
            for (int ms : {200, 500, 1000, 1300})
                QTimer::singleShot(ms, w, [w] { w->update(); });
        }
        QTimer::singleShot(kNext, w, [w, time] { look(w, time + 1); });
        return;
    }
}

// (on Android's thread)
void JNICALL missing(JNIEnv *, jclass, jint viewId, jint time, jboolean steppedIn)
{
    if (QCoreApplication *app = QCoreApplication::instance())
        QMetaObject::invokeMethod(app, [viewId, time, steppedIn] { lookAgain(viewId, time, steppedIn); }, Qt::QueuedConnection);
}

bool canAnswer()
{
    static const JNINativeMethod methods[] = {{"missing", "(IIZ)V", reinterpret_cast<void *>(missing)}};
    QJniEnvironment env;
    return env.registerNativeMethods(kLooks, methods, 1);
}
} // namespace

void seeThatItShows(QWidget *w)
{
    static const bool answers = canAnswer();
    if (!answers)
        return;
    for (int ms : {kSoon, kLater})
        QTimer::singleShot(ms, w, [w] { look(w, 0); });
}

} // namespace mobile
} // namespace qb
