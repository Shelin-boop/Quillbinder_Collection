#pragma once
// rc8 (item 277; Android 0.106.0, item 343): a pointer and keys from outside the program, as a writer's mouse and keyboard reach
// it; the events of QTest stay inside the program. On the tablet through Android's own input path (tests/android/java/
// TestInput.java: the app's events into the window in front, a second process's too). (rc8 began it on Linux with KWin's fake
// input over Wayland; since Android 0.109.0, item 369 stage 3b, that half is in the Linux line alone. The file keeps its name.)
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

    // makes the input ready (on the tablet there is nothing to connect to); false with the reason
    bool open(QString *why);
    bool isOpen() const { return m_input != nullptr; }
    // the pointer to a point of the screen, in its pixels (the screen starts at 0,0)
    void moveTo(double x, double y);
    // a mouse button (0x110 left, 0x111 right) or a key (Linux's key codes, which the cases were written with and which are mapped
    // to Android's: 29 left Ctrl, 42 left Shift, 87 F11, 1 Escape, 28 Return), down or up
    void button(unsigned code, bool down);
    void key(unsigned code, bool down);
    // a key pressed and let go, with these keys held while it is pressed
    void tap(unsigned code, std::initializer_list<unsigned> held = {});
    void close();

private:
    void flush();
    void *m_input = nullptr;
};

} // namespace cs
