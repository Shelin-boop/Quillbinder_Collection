// Quillbinder: a window that the program opened is on the screen (see Mobile.h, seeThatItShows). Android 0.109.2.
#include "android/Mobile.h"

#include <QGuiApplication>
#include <QJniObject>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <QWindow>

namespace qb {
namespace mobile {

namespace {
constexpr auto kLooks = "io/github/shelin_boop/quillbinder/WindowOnScreen";
constexpr int kSoon = 250, kLater = 1500; // (ms after it was opened: the first is hardly noticed, the second is for a busy tablet)
constexpr int kAnswered = 200, kSurely = 1000, kAgain = 300; // (ms after Android was asked)

int found() { return QJniObject::callStaticMethod<jint>(kLooks, "found", "()I"); }

void look(QWidget *w)
{
    QWindow *window = w->windowHandle();
    if (!w->isVisible() || !window || !window->isVisible() || !window->handle())
        return;
    // (Qt's window id on Android is the view itself)
    const QJniObject view(reinterpret_cast<jobject>(window->winId()));
    if (!view.isValid())
        return;
    const int before = found();
    const QString name = w->objectName().isEmpty() ? QString::fromLatin1(w->metaObject()->className()) : w->objectName();
    QJniObject::callStaticMethod<void>(kLooks, "look", "(Landroid/view/View;Ljava/lang/String;Z)V", view.object(), QJniObject::fromString(name).object<jstring>(),
                                       jboolean(QGuiApplication::topLevelAt(window->geometry().center()) == window));
    // A view that was given its size back shows its last picture, drawn for the wrong size and stretched, and Qt doesn't know that (A-W08).
    // (Drawn twice: the first picture may still go into a buffer of the wrong size.)
    for (int ms : {kAnswered, kSurely})
        QTimer::singleShot(ms, w, [w, before] {
            if (found() == before)
                return;
            w->update();
            QTimer::singleShot(kAgain, w, [w] { w->update(); });
        });
}
} // namespace

void seeThatItShows(QWidget *w)
{
    for (int ms : {kSoon, kLater})
        QTimer::singleShot(ms, w, [w] { look(w); });
}

} // namespace mobile
} // namespace qb
