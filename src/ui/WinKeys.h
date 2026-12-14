// Windows 0.106.0 (item 310): on Windows the left Ctrl and Alt keys together are also AltGr. Where the keyboard layout types a
// character with Ctrl+Alt and a key (German: Ctrl+Alt+7, 8, 9, 0 give { [ ] }; Turkish Q: Ctrl+Alt+I gives i without a dot ...),
// the key types that character and runs no shortcut of the program; the command stays in its menu and on its toolbar. Keys
// that type nothing with Ctrl+Alt keep their commands. Windows' own path; on the other systems nothing is installed.
#pragma once

#include <QString>

class QObject;

namespace qb {
namespace winkeys {

// Installs the filter on the application (Windows only; nothing elsewhere).
void install(QObject *app);

// The character the keyboard layout types for the key (virtual-key code and scan code) with Ctrl+Alt (and Shift), or ""
// when it types none or only a control character. layout: an HKL (0: the layout of the calling thread). Windows only;
// "" elsewhere. Also for the checks (v0106w: the German, US, Turkish Q and Brazilian layouts).
QString typedWithCtrlAlt(quint32 virtualKey, quint32 scanCode, bool shift, quintptr layout = 0);

} // namespace winkeys
} // namespace qb
