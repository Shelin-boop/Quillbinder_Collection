#pragma once
// "Start when I sign in to this computer": a .desktop file in ~/.config/autostart, as the desktops of Linux read it. It starts the
// AppImage (or the program itself, when it runs unpacked) with --background: no window, only the symbol in the taskbar.
#include <QString>

namespace qbts {
namespace autostart {

QString file();
bool isOn();
bool set(bool on, QString *error = nullptr);
// the program was moved (another file name of a new version): the entry that is there gets the place it has now
void refresh();

} // namespace autostart
} // namespace qbts
