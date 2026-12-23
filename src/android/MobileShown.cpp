// Quillbinder: a window that the program opened is on the screen (see Mobile.h, seeThatItShows). Android 0.109.2.
#include "android/Mobile.h"

#include <QGuiApplication>
#include <QJniObject>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <QWindow>
#include <functional>
#include <private/qguiapplication_p.h> // DIAGNOSIS ONLY
#include <qpa/qwindowsysteminterface.h> // DIAGNOSIS ONLY

namespace qb {
namespace mobile {

int g_diagWay = 0; // DIAGNOSIS ONLY
namespace {
constexpr auto kLooks = "io/github/shelin_boop/quillbinder/WindowOnScreen";
constexpr int kSoon = 250, kLater = 1500; // (ms after it was opened: the first is hardly noticed, the second is for a busy tablet)
constexpr int kAnswered = 200, kSurely = 1000; // (ms after Android was asked)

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
    // A view that was given its size back has lost its picture, and Qt doesn't know that: the window was there, took taps and stayed empty
    // (A-W08).
    const auto again = [w, before](int ms, std::function<void()> what) {
        QTimer::singleShot(ms, w, [w, before, what] {
            if (found() != before && w->isVisible() && w->windowHandle())
                what();
        });
    };
    const auto draw = [w] { w->update(); };
    const auto anew = [w] { // (as Qt does it when Android takes a window's surface away and gives it back)
        QWindowSystemInterface::handleExposeEvent<QWindowSystemInterface::SynchronousDelivery>(w->windowHandle(), QRegion());
        QWindowSystemInterface::handleExposeEvent<QWindowSystemInterface::SynchronousDelivery>(w->windowHandle(), QRegion(QRect(QPoint(), w->windowHandle()->size())));
    };
    switch (g_diagWay) {
    case 1: again(200, draw); again(1000, draw); break;
    case 2: for (int ms : {100, 200, 300, 500, 700, 900, 1200}) again(ms, draw); break;
    case 3: again(200, [w] { QJniObject::callStaticMethod<void>(kLooks, "anew", "(Landroid/view/View;)V", reinterpret_cast<jobject>(w->windowHandle()->winId())); }); break;
    case 4: again(200, anew); break;
    case 5: again(200, anew); again(500, draw); again(800, draw); break;
    case 6: again(200, [w] { w->resize(w->size() + QSize(1, 1)); }); again(400, [w] { w->resize(w->size() - QSize(1, 1)); }); break;
    default: break;
    }
}
} // namespace

void seeThatItShows(QWidget *w)
{
    for (int ms : {kSoon, kLater})
        QTimer::singleShot(ms, w, [w] { look(w); });
}

} // namespace mobile
} // namespace qb
