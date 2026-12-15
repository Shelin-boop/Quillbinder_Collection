// rc8 (item 277): see wl_fake_input.h. The protocol's requests are written here by hand (their order and argument types as KDE's
// fake-input protocol defines them, versions 1 to 4); no generated code, no headers of libwayland.
#include "wl_fake_input.h"

#include <QThread>

#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <iterator>
#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#include <QStringList>
#include <QThread>
#include <iterator>
#endif
#ifdef Q_OS_WIN
#include <windows.h>
#endif

#if !defined(Q_OS_WIN) && defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
#include <dlfcn.h>
#define QB_WL_FAKE_INPUT 1
#endif

namespace cs {

#ifdef QB_WL_FAKE_INPUT
namespace {

// the ABI of libwayland-client (stable since 1.0): an interface and its messages
struct WlMessage {
    const char *name;
    const char *signature;
    const void **types;
};
struct WlInterface {
    const char *name;
    int version;
    int methodCount;
    const WlMessage *methods;
    int eventCount;
    const WlMessage *events;
};

const void *g_noTypes[4] = {nullptr, nullptr, nullptr, nullptr};
// org_kde_kwin_fake_input's requests, in their protocol order (opcode = index)
const WlMessage kFakeInputRequests[] = {
    {"authenticate", "ss", g_noTypes},
    {"pointer_motion", "ff", g_noTypes},
    {"button", "uu", g_noTypes},
    {"axis", "uf", g_noTypes},
    {"touch_down", "2uff", g_noTypes},
    {"touch_motion", "2uff", g_noTypes},
    {"touch_up", "2u", g_noTypes},
    {"touch_cancel", "2", g_noTypes},
    {"touch_frame", "2", g_noTypes},
    {"pointer_motion_absolute", "3ff", g_noTypes},
    {"keyboard_key", "4uu", g_noTypes},
};
const WlInterface kFakeInput = {"org_kde_kwin_fake_input", 4, int(sizeof kFakeInputRequests / sizeof kFakeInputRequests[0]), kFakeInputRequests, 0, nullptr};
enum : uint32_t { Authenticate = 0, Button = 2, MotionAbsolute = 9, KeyboardKey = 10 };

using Connect = void *(*)(const char *);
using Disconnect = void (*)(void *);
using Roundtrip = int (*)(void *);
using Flush = int (*)(void *);
using MarshalFlags = void *(*)(void *, uint32_t, const WlInterface *, uint32_t, uint32_t, ...);
using AddListener = int (*)(void *, void (**)(void), void *);
using GetVersion = uint32_t (*)(void *);
using Destroy = void (*)(void *);

struct Fns {
    Connect connect = nullptr;
    Disconnect disconnect = nullptr;
    Roundtrip roundtrip = nullptr;
    Flush flush = nullptr;
    MarshalFlags marshal = nullptr;
    AddListener addListener = nullptr;
    GetVersion version = nullptr;
    Destroy destroy = nullptr;
    const WlInterface *registryInterface = nullptr;
};
Fns g_fn;

struct Found {
    uint32_t name = 0, version = 0;
};

void onGlobal(void *data, void *, uint32_t name, const char *interface, uint32_t version)
{
    if (std::strcmp(interface, kFakeInput.name) == 0) {
        auto *f = static_cast<Found *>(data);
        f->name = name;
        f->version = version;
    }
}
void onGlobalRemove(void *, void *, uint32_t) {}
struct RegistryListener {
    void (*global)(void *, void *, uint32_t, const char *, uint32_t);
    void (*globalRemove)(void *, void *, uint32_t);
};
const RegistryListener kRegistryListener = {onGlobal, onGlobalRemove};
Found g_found;

int32_t fixed(double v) { return int32_t(v * 256.0); }

} // namespace

bool FakeInput::open(QString *why)
{
    if (m_input)
        return true;
    if (qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) {
        *why = QStringLiteral("no Wayland session (WAYLAND_DISPLAY is not set)");
        return false;
    }
    m_lib = dlopen("libwayland-client.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!m_lib) {
        *why = QStringLiteral("libwayland-client.so.0 cannot be opened");
        return false;
    }
    g_fn.connect = reinterpret_cast<Connect>(dlsym(m_lib, "wl_display_connect"));
    g_fn.disconnect = reinterpret_cast<Disconnect>(dlsym(m_lib, "wl_display_disconnect"));
    g_fn.roundtrip = reinterpret_cast<Roundtrip>(dlsym(m_lib, "wl_display_roundtrip"));
    g_fn.flush = reinterpret_cast<Flush>(dlsym(m_lib, "wl_display_flush"));
    g_fn.marshal = reinterpret_cast<MarshalFlags>(dlsym(m_lib, "wl_proxy_marshal_flags"));
    g_fn.addListener = reinterpret_cast<AddListener>(dlsym(m_lib, "wl_proxy_add_listener"));
    g_fn.version = reinterpret_cast<GetVersion>(dlsym(m_lib, "wl_proxy_get_version"));
    g_fn.destroy = reinterpret_cast<Destroy>(dlsym(m_lib, "wl_proxy_destroy"));
    g_fn.registryInterface = static_cast<const WlInterface *>(dlsym(m_lib, "wl_registry_interface"));
    if (!g_fn.connect || !g_fn.roundtrip || !g_fn.marshal || !g_fn.addListener || !g_fn.version || !g_fn.registryInterface) {
        *why = QStringLiteral("libwayland-client lacks wl_proxy_marshal_flags (older than 1.20)");
        return false;
    }
    m_display = g_fn.connect(nullptr);
    if (!m_display) {
        *why = QStringLiteral("the Wayland display %1 does not answer").arg(qEnvironmentVariable("WAYLAND_DISPLAY"));
        return false;
    }
    // wl_display.get_registry (opcode 1)
    m_registry = g_fn.marshal(m_display, 1, g_fn.registryInterface, g_fn.version(m_display), 0, nullptr);
    g_found = Found();
    g_fn.addListener(m_registry, reinterpret_cast<void (**)(void)>(const_cast<RegistryListener *>(&kRegistryListener)), &g_found);
    g_fn.roundtrip(m_display);
    if (!g_found.name) {
        *why = QStringLiteral("the compositor offers no fake input (KWin without KWIN_WAYLAND_NO_PERMISSION_CHECKS=1?)");
        return false;
    }
    m_version = qMin<uint32_t>(g_found.version, 4);
    if (m_version < 4) {
        *why = QStringLiteral("the compositor's fake input is version %1 (4 is needed for keys)").arg(m_version);
        return false;
    }
    // wl_registry.bind (opcode 0): name, interface name, version, new id
    m_input = g_fn.marshal(m_registry, 0, &kFakeInput, m_version, 0, g_found.name, kFakeInput.name, m_version, nullptr);
    g_fn.marshal(m_input, Authenticate, nullptr, m_version, 0, "Quillbinder system test", "the toolbar and full screen test (item 277)");
    g_fn.roundtrip(m_display);
    return true;
}

void FakeInput::flush()
{
    if (m_display)
        g_fn.roundtrip(m_display);
}

void FakeInput::moveTo(double x, double y)
{
    if (!m_input)
        return;
    g_fn.marshal(m_input, MotionAbsolute, nullptr, m_version, 0, fixed(x), fixed(y));
    flush();
}

void FakeInput::button(unsigned code, bool down)
{
    if (!m_input)
        return;
    g_fn.marshal(m_input, Button, nullptr, m_version, 0, uint32_t(code), uint32_t(down ? 1 : 0));
    flush();
}

void FakeInput::key(unsigned code, bool down)
{
    if (!m_input)
        return;
    g_fn.marshal(m_input, KeyboardKey, nullptr, m_version, 0, uint32_t(code), uint32_t(down ? 1 : 0));
    flush();
}

void FakeInput::tap(unsigned code, std::initializer_list<unsigned> held)
{
    for (unsigned h : held) {
        key(h, true);
        QThread::msleep(30);
    }
    key(code, true);
    QThread::msleep(40);
    key(code, false);
    for (auto it = held.end(); it != held.begin();) {
        --it;
        QThread::msleep(30);
        key(*it, false);
    }
}

void FakeInput::close()
{
    if (m_display) {
        if (m_input && g_fn.destroy)
            g_fn.destroy(m_input);
        if (m_registry && g_fn.destroy)
            g_fn.destroy(m_registry);
        g_fn.disconnect(m_display);
    }
    m_input = m_registry = m_display = nullptr;
    if (m_lib)
        dlclose(m_lib);
    m_lib = nullptr;
}

#elif defined(Q_OS_WIN)

// Windows 0.106.0 (item 302): the same pointer and keys on the Windows machine's own desktop, through SendInput, as a writer's mouse
// and keyboard reach the program there (X-17, X-18); Linux's key codes are mapped to Windows' virtual keys

namespace {

WORD vkOfLinux(unsigned code)
{
    switch (code) {
    case 1: return VK_ESCAPE;
    case 28: return VK_RETURN;
    case 29: return VK_LCONTROL;
    case 42: return VK_LSHIFT;
    case 56: return VK_LMENU;
    case 57: return VK_SPACE;
    case 15: return VK_TAB;
    case 87: return VK_F11;
    case 88: return VK_F12;
    case 103: return VK_UP;
    case 108: return VK_DOWN;
    case 105: return VK_LEFT;
    case 106: return VK_RIGHT;
    default: return 0;
    }
}

void sendOne(INPUT in)
{
    SendInput(1, &in, sizeof in);
}

} // namespace

bool FakeInput::open(QString *why)
{
    Q_UNUSED(why);
    m_input = reinterpret_cast<void *>(1);   // (no connection to make: SendInput reaches the desktop the case runs on)
    return true;
}
void FakeInput::flush() { QThread::msleep(15); }
void FakeInput::moveTo(double x, double y)
{
    // in the desktop's own pixels; the case calibrates where the pointer arrives in the program's window
    SetCursorPos(int(x + 0.5), int(y + 0.5));
    INPUT in = {};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;   // a move of no distance, so that the window under the pointer hears of it
    sendOne(in);
    flush();
}
void FakeInput::button(unsigned code, bool down)
{
    INPUT in = {};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = code == 0x111 ? (down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP) : (down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP);
    sendOne(in);
    flush();
}
void FakeInput::key(unsigned code, bool down)
{
    const WORD vk = vkOfLinux(code);
    if (!vk)
        return;
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.wScan = WORD(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    in.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    if (vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT)
        in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    sendOne(in);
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

#elif defined(Q_OS_ANDROID)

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

#else

bool FakeInput::open(QString *why)
{
    *why = QStringLiteral("fake input exists only on Linux, Windows and Android");
    return false;
}
void FakeInput::flush() {}
void FakeInput::moveTo(double, double) {}
void FakeInput::button(unsigned, bool) {}
void FakeInput::key(unsigned, bool) {}
void FakeInput::tap(unsigned, std::initializer_list<unsigned>) {}
void FakeInput::close() {}

#endif

FakeInput::~FakeInput() { close(); }

} // namespace cs
