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

void look(QWidget *w)
{
    QWindow *window = w->windowHandle();
    if (!w->isVisible() || !window || !window->isVisible() || !window->handle())
        return;
    // (Qt's window id on Android is the view itself)
    const QJniObject view(reinterpret_cast<jobject>(window->winId()));
    if (!view.isValid())
        return;
    const QString name = w->objectName().isEmpty() ? QString::fromLatin1(w->metaObject()->className()) : w->objectName();
    QJniObject::callStaticMethod<void>(kLooks, "look", "(Landroid/view/View;Ljava/lang/String;Z)V", view.object(), QJniObject::fromString(name).object<jstring>(),
                                       jboolean(QGuiApplication::topLevelAt(window->geometry().center()) == window));
}
} // namespace

void seeThatItShows(QWidget *w)
{
    for (int ms : {kSoon, kLater})
        QTimer::singleShot(ms, w, [w] { look(w); });
}

} // namespace mobile
} // namespace qb
