// rc8 (item 277; Android 0.106.0, item 343): see wl_fake_input.h. The pointer and keys from outside the program on the tablet.
// (Android 0.109.0, item 369 stage 3b: the Linux half, KWin's fake input over Wayland, is in the Linux line alone.)
#include "wl_fake_input.h"

#include <QJniEnvironment>
#include <QJniObject>
#include <QStringList>
#include <QThread>

#include <initializer_list>
#include <iterator>

namespace cs {

// Android 0.106.0 (item 343): the same pointer and keys on the tablet, through Android's own input path (tests/android/java/TestInput.java:
// the app's events into the window in front, a second process's too), as a writer's mouse and keyboard reach the program there (X-17,
// X-18); Linux's key codes are mapped to Android's, the pointer's place is in the screen's pixels

namespace {

int androidKeyOfLinux(unsigned code)
{
    switch (code) {
    case 1: return 111;    // KEYCODE_ESCAPE
    case 28: return 66;    // KEYCODE_ENTER
    case 29: return 113;   // KEYCODE_CTRL_LEFT
    case 42: return 59;    // KEYCODE_SHIFT_LEFT
    case 56: return 57;    // KEYCODE_ALT_LEFT
    case 57: return 62;    // KEYCODE_SPACE
    case 15: return 61;    // KEYCODE_TAB
    case 87: return 141;   // KEYCODE_F11
    case 88: return 142;   // KEYCODE_F12
    case 103: return 19;   // KEYCODE_DPAD_UP
    case 108: return 20;   // KEYCODE_DPAD_DOWN
    case 105: return 21;   // KEYCODE_DPAD_LEFT
    case 106: return 22;   // KEYCODE_DPAD_RIGHT
    default: return 0;
    }
}

bool mouseSteps(const QStringList &steps)
{
    QJniEnvironment env;
    jobjectArray a = env->NewObjectArray(jsize(steps.size()), env.findClass("java/lang/String"), nullptr);
    for (int i = 0; i < steps.size(); ++i) {
        const QJniObject s = QJniObject::fromString(steps.at(i));
        env->SetObjectArrayElement(a, jsize(i), s.object<jstring>());
    }
    const QJniObject arr = QJniObject::fromLocalRef(a);
    return QJniObject::callStaticMethod<jboolean>("io/github/shelin_boop/quillbinder/TestInput", "mouse", "([Ljava/lang/String;)Z",
                                                  arr.object<jobjectArray>());
}

} // namespace

bool FakeInput::open(QString *why)
{
    Q_UNUSED(why);
    m_input = reinterpret_cast<void *>(1);   // (no connection to make: the app's events reach the window in front)
    return true;
}
void FakeInput::flush() { QThread::msleep(15); }
void FakeInput::moveTo(double x, double y)
{
    mouseSteps({QStringLiteral("move %1 %2").arg(qRound(x)).arg(qRound(y))});
    flush();
}
void FakeInput::button(unsigned code, bool down)
{
    mouseSteps({QStringLiteral("%1 %2").arg(down ? QStringLiteral("down") : QStringLiteral("up")).arg(code == 0x111 ? 3 : 1)});
    flush();
}
void FakeInput::key(unsigned code, bool down)
{
    const int k = androidKeyOfLinux(code);
    if (!k)
        return;
    QJniObject::callStaticMethod<jboolean>("io/github/shelin_boop/quillbinder/TestInput", "key", "(IZ)Z", jint(k), jboolean(down));
    flush();
}
void FakeInput::tap(unsigned code, std::initializer_list<unsigned> held)
{
    for (unsigned h : held)
        key(h, true);
    key(code, true);
    key(code, false);
    for (auto it = std::rbegin(held); it != std::rend(held); ++it)
        key(*it, false);
}
void FakeInput::close() { m_input = nullptr; }


FakeInput::~FakeInput() { close(); }

} // namespace cs
