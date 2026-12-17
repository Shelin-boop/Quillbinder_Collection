#pragma once
// 1.0 (card N4, item 164): the link of an invitation (quillbinder://join?code=...) opens Quillbinder's Join window, filled in;
// nothing joins without the writer's Join. The program registers itself for the links of this user while sync over the
// internet is on, if the writer said yes when it was first switched on (asked once), and removes the registration when it
// is switched off:
//   - Linux: quillbinder-join.desktop in the user's own applications folder ($XDG_DATA_HOME/applications) for
//     x-scheme-handler/quillbinder, the default in the user's mimeapps.list ($XDG_CONFIG_HOME), the file that xdg-mime
//     writes; the program's path (the AppImage's) is written again at each start while WAN is on
//   - Windows: HKEY_CURRENT_USER\Software\Classes\quillbinder with "URL Protocol" (no admin; a suite's key through
//     QB_TEST_SHELL_CLASSES, as WinShell's)
//   - Android: the activity alias JoinLink (VIEW, DEFAULT, BROWSABLE, scheme quillbinder, host join) of the manifest is
//     switched on and off; the program takes the link through QDesktopServices::setUrlHandler
// A second start with a link as its argument hands it to a running program of this device (the instance link) and ends.
#include <QObject>
#include <QString>
#include <QUrl>

namespace qb {
namespace joinlink {

enum class Answer { Unasked, Yes, No };
Answer answer();                 // the writer's answer to "Open invitation links with Quillbinder?"
void setAnswer(Answer a);

bool registerHandler(QString *why = nullptr);
bool unregisterHandler(QString *why = nullptr);
bool isRegistered();
// registers or removes as WAN and the answer say (the program's start, WAN switched on or off)
void follow(bool wanOn);

// where it writes (the suites; Linux)
QString desktopFile();
QString mimeAppsFile();
// the command a link starts (Linux Exec line, Windows registry command)
QString openCommand();

// a link (or a code) reached this program: the Join window opens with it (the first window's Live Sync takes it)
void open(const QString &codeOrLink);
// main(): a start with a link: a running program of this device takes it (true: this start can end)
bool handToRunning(const QString &link);

// what a link is handed through inside the program (LiveSyncUi listens)
class Notifier : public QObject
{
    Q_OBJECT
public:
    static Notifier &instance();
    // (Android) QDesktopServices's URL handler
    Q_INVOKABLE void openUrl(const QUrl &url);
signals:
    void linkOpened();
};

} // namespace joinlink
} // namespace qb
