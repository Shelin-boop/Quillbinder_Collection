#pragma once
// rc8 (item 277): a pointer and keys from outside the program in KWin's virtual Wayland session: the compositor's fake input
// (org_kde_kwin_fake_input), as a writer's mouse and keyboard reach the program through KWin. xdotool and XTest do not reach a
// Wayland program; the events of QTest stay inside the program and pass by the compositor.
//
// libwayland-client is opened at run time (dlopen): the test machines have the library (Qt's Wayland plug-in needs it), not its
// headers. KWin lets a client use fake input only with KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 (tools/run-kwin-case.sh sets it).
// Linux only; elsewhere open() says why not.
#include <QString>

#include <initializer_list>

namespace cs {

class FakeInput
{
public:
    FakeInput() = default;
    ~FakeInput();
    FakeInput(const FakeInput &) = delete;
    FakeInput &operator=(const FakeInput &) = delete;

    // connects to $WAYLAND_DISPLAY and binds the compositor's fake input; false with the reason
    bool open(QString *why);
    bool isOpen() const { return m_input != nullptr; }
    // the pointer to a point of the compositor's space (the output starts at 0,0)
    void moveTo(double x, double y);
    // a mouse button (Linux's codes: 0x110 left, 0x111 right) or a key (Linux's key codes: 29 left Ctrl, 42 left Shift, 87 F11,
    // 1 Escape, 28 Return), down or up
    void button(unsigned code, bool down);
    void key(unsigned code, bool down);
    // a key pressed and let go, with these keys held while it is pressed
    void tap(unsigned code, std::initializer_list<unsigned> held = {});
    void close();

private:
    void flush();
    void *m_lib = nullptr;
    void *m_display = nullptr;
    void *m_registry = nullptr;
    void *m_input = nullptr;
    unsigned m_version = 0;
};

} // namespace cs
