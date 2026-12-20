// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#ifdef Q_OS_WIN
#include <QApplication>
#include <QTest>
#include <cstdio>
#include <QWidget>
#include <qt_windows.h>
#include <atomic>
#include <thread>

// Only the dedicated test desktop may receive system-wide mouse events.
// OLE owns the UI thread during a drag, so a Qt timer cannot release the button.
inline bool windowsDrag(QWidget *source, QPoint from, QWidget *target, QPoint to, bool alt = false)
{
    if (qEnvironmentVariableIntValue("QB_NATIVE_DRAG") != 1)
        return false;
    QWidget *window = source->window();
    window->raise();
    window->activateWindow();
    const bool activated = QTest::qWaitForWindowActive(window, 3000);
    QTest::qWait(250);
    const QPoint a = source->mapToGlobal(from), b = target->mapToGlobal(to);
    const bool active = activated && window->isActiveWindow();
    const bool atSource = QApplication::widgetAt(a) == source;
    const bool atTarget = QApplication::widgetAt(b) == target;
    const bool scale = qFuzzyCompare(window->devicePixelRatioF(), 1.0);
    if (!active || !atSource || !atTarget || !scale) {
        // Qt warnings can go to the debugger on Windows. Keep these fixed
        // labels in the suite log without recording window names or paths.
        std::printf("Drag preconditions: active/source/target/scale %s %s %s %s\n",
                    active ? "true" : "false", atSource ? "true" : "false",
                    atTarget ? "true" : "false", scale ? "true" : "false");
        return false;
    }

    std::atomic<bool> done{false};
    bool ok = false;
    std::thread input([&] {
        auto mouse = [](DWORD flags) {
            INPUT event{};
            event.type = INPUT_MOUSE;
            event.mi.dwFlags = flags;
            return SendInput(1, &event, sizeof(INPUT)) == 1;
        };
        auto menu = [](DWORD flags) {
            INPUT event{};
            event.type = INPUT_KEYBOARD;
            event.ki.wVk = VK_MENU;
            event.ki.dwFlags = flags;
            return SendInput(1, &event, sizeof(INPUT)) == 1;
        };
        ok = SetCursorPos(a.x(), a.y());
        Sleep(150);
        if (ok && mouse(MOUSEEVENTF_LEFTDOWN)) {
            Sleep(150);
            for (int i = 1; i <= 8; ++i) {
                const QPoint p = a + (b - a) * i / 8;
                if (i == 5 && alt)
                    ok = menu(0) && ok;
                ok = SetCursorPos(p.x(), p.y()) && ok;
                Sleep(100);
            }
            Sleep(200);
            ok = mouse(MOUSEEVENTF_LEFTUP) && ok;
            Sleep(150);
            if (alt)
                ok = menu(KEYEVENTF_KEYUP) && ok;
        } else {
            ok = false;
        }
        done = true;
    });
    while (!done)
        QTest::qWait(25);
    input.join();
    QTest::qWait(400);
    if (!ok)
        std::puts("Drag native input failed");
    return ok;
}
#endif
