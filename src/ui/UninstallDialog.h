#pragma once
// 0.104.0 (item 235): Help > Uninstall Quillbinder... (Linux and Windows; not on Android). The window says what goes and what stays
// (core/Uninstall.h), offers to save the encryption keys first (keyfolder::exportKeys: the folder "Quillbinder Keys yyyy-mm-dd"),
// and runs only after Uninstall is pressed; while this computer has encryption keys, Uninstall waits until they were saved or the
// writer ticks that they are not needed. Then the window's project is closed (saved), Live Sync is turned off (a hosted project is
// handed to another device, when one is online, as when the last window closes), the program's secrets leave the key store, the entry
// leaves the application menu, the files go, and the program ends at once without writing anything again.
// Object names: uninstallDialog, uninstallList, uninstallKeys, uninstallSaveKeys, uninstallNoCopy, uninstallRun.
#include "core/Uninstall.h"

#include <QDialog>

class QCheckBox;
class QLabel;
class QPushButton;

namespace qb {

class MainWindow;

class UninstallDialog : public QDialog
{
    Q_OBJECT
public:
    explicit UninstallDialog(const uninstall::Plan &plan, bool hasKeys, QWidget *parent = nullptr);
    // what the window shows (the checks)
    QString listText() const;
    // 0.109.0 (the audit of 2026-12-18, item 381): the writer's own files that go too (the personal dictionary, the compile
    // formats the writer made), named in the window; "Save a Copy..." copies them into a folder of the writer's choice
    static QStringList ownFiles();
    bool copyOwnFiles(const QString &intoFolder, QString *madeFolder = nullptr);
    // the keys were saved through the window (or the writer ticked that no copy is needed)
    bool keysHandled() const;

private:
    void saveKeys();
    void update();
    uninstall::Plan m_plan;
    bool m_hasKeys = false;
    bool m_saved = false;
    QLabel *m_list = nullptr;
    QLabel *m_keys = nullptr;
    QPushButton *m_save = nullptr;
    QCheckBox *m_noCopy = nullptr;
    QPushButton *m_run = nullptr;
};

namespace uninstallui {
// The places that stay that the window adds to the plan: the backup folder, the welcome project, the open project.
QStringList keptPlaces(MainWindow *w);
// whether this computer has encryption keys (the key ring has a secret key)
bool hasKeys();
// 0.105.0 (item 244): the system's own places the program wrote for this user (the application menu or Start menu entry, the desktop
// shortcut and file types on Windows, the invitation links' registration); part of run()
void removeSystemEntries();
// The whole run after the window's Uninstall: false and `failed` when the project could not be closed or something stayed. With
// `exitAfter` the program ends at once (std::_Exit) when everything went; the checks pass false.
bool run(MainWindow *w, const uninstall::Plan &plan, bool exitAfter, QStringList *failed);
} // namespace uninstallui

} // namespace qb
