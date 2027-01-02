// Android 0.100.0 (to-do item 112): the pen's facts from packaging/android/package/src/.../PenActivity.java into the program's
// PenInput (src/ui/PenInput.h), as Qt's tablet events feed it on Linux and Windows. Android calls the two functions on its
// own thread; the sample is handed to the window's thread in order, as a queued call to the application object.
// Android 0.109.2: and when the pen came down, for MobileTouch.cpp (a way up that got lost), and the help text's window, which
// PenActivity takes out of the way of a tap.
#include "android/Mobile.h"
#include "ui/PenInput.h"

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QWidget>
#include <atomic>

namespace qb {
namespace mobile {

namespace {
Q_LOGGING_CATEGORY(lcPen, "qb.pen")
std::atomic<int> g_palms{0};
std::atomic<ulong> g_cameDown{0};

void JNICALL penSample(JNIEnv *, jclass, jboolean inRange, jboolean tipDown, jboolean side, jboolean eraser, jfloat pressure, jlong cameDown)
{
    if (cameDown)
        g_cameDown = ulong(cameDown); // (known before Qt gets the event itself)
    PenInput::Sample s;
    s.told = true;
    s.inRange = inRange;
    s.tipDown = tipDown;
    s.sideButton = side;
    s.eraser = eraser;
    s.pressure = qBound(0.0, double(pressure), 1.0);
    // (audit ANDROIDCODE-8) the program's application object as the receiver: it lives on the window's thread (PenInput's
    // instance is made there in registerPen, never first here on Android's thread)
    if (QCoreApplication *app = QCoreApplication::instance())
        QMetaObject::invokeMethod(app, [s] { PenInput::instance().feed(s); }, Qt::QueuedConnection);
}

void JNICALL palmCanceled(JNIEnv *, jclass)
{
    const int n = ++g_palms;
    if (n == 1 || n % 100 == 0)
        qCInfo(lcPen, "pen: Android cancelled %d touch(es) as a resting palm", n);
}
} // namespace

void registerPen()
{
    // (audit ANDROIDCODE-8) made here, on the window's thread, before Android's thread may send the first sample
    PenInput::instance();
    static const JNINativeMethod methods[] = {
        {"penSample", "(ZZZZFJ)V", reinterpret_cast<void *>(penSample)},
        {"palmCanceled", "()V", reinterpret_cast<void *>(palmCanceled)},
    };
    QJniEnvironment env;
    if (!env.registerNativeMethods("io/github/shelin_boop/quillbinder/PenActivity", methods, 2)) {
        qCWarning(lcPen, "pen: the pen's events cannot be read (PenActivity not found): Qt's touch events only");
        return;
    }
    QJniObject::callStaticMethod<void>("io/github/shelin_boop/quillbinder/PenActivity", "nativeReady", "()V");
    qCInfo(lcPen, "pen: the pen's events are read (barrel button, eraser, hovering)");
}

ulong penCameDown()
{
    return g_cameDown;
}

void helpTextShows(QWidget *text)
{
    // (Qt's window id on Android is the view itself)
    const QJniObject view(reinterpret_cast<jobject>(text->winId()));
    if (view.isValid())
        view.callMethod<void>("setTag", "(Ljava/lang/Object;)V", QJniObject::fromString(QStringLiteral("qb_help_text")).object());
}

} // namespace mobile
} // namespace qb
