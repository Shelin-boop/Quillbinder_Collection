#pragma once
// Help > Encryption of Projects (0.113.0): docs/encryption-guide.md in the program's language, in a window like the manual's: what encryption does, in the words of
// a writer, and how a project is opened again, with Quillbinder and without it. The link qb-do:decrypt in its text opens Decrypt a Project... (DecryptCopyDialog.h);
// qb-copy:windows and qb-copy:linux put the commands for GnuPG on the clipboard (crypto::projectkeys::gpgCommands).
#include <functional>

class QWidget;

namespace qb {
class ManualWindow;

namespace encryptionguide {

// Opens the guide, or shows its window again. decrypt: what the link does
ManualWindow *show(QWidget *parent, std::function<void()> decrypt);
// Closes it, when it is open
void close();

} // namespace encryptionguide
} // namespace qb
