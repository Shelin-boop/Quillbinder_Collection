#pragma once
// "Start when I sign in to this computer": the entry of this user in the list of programs that Windows starts by itself
// (HKEY_CURRENT_USER, Run; Settings > Apps > Startup shows it). It starts the program with --background: no window, only the symbol in
// the taskbar.
#include <QString>

namespace qbts {
namespace autostart {

bool isOn();                                  // in the list, and not switched off in Windows' settings
bool set(bool on, QString *error = nullptr);
// the program was moved (another folder of a new version): the entry that is there gets the place it has now
void refresh();
// the line that Windows starts
QString command();

// the checks: another place in the registry than Windows' own
void setPlaceForTest(const QString &key);

} // namespace autostart
} // namespace qbts
