#pragma once
#include "core/Addons.h"

#include <QDialog>

class QLabel;
class QListWidget;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;
class QTextBrowser;
class QWidget;

namespace qb {

// Shows what a package contains and installs it after confirmation.
// Returns true if something was installed. If the program has to be
// restarted and the user agrees, *restart is set.
bool runInstallPackage(QWidget *parent, const QString &file, bool *restart = nullptr);

// Starts the program again (through the AppImage, so that a newly
// installed program version is picked up).
bool relaunchApplication();

// Readable description of a package for the install window (HTML).
QString describePackage(const addons::PackageInfo &info);
// 0.94.0: the technical lines of the package's add-ons (collapsed under "Details" in the install window), empty when none
QString describeDetails(const addons::PackageInfo &info);

// Help > Add-ons and Updates > Add-on Manager. 0.114.0 (cleanup of old options): one list, the parts of the program; the section with
// the program's versions went (a version is one complete file since 0.107.0), "Open Folder" too, and what other people made has a
// section of its own that is there only when something of theirs is installed.
class AddonManagerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AddonManagerDialog(QWidget *parent = nullptr);
    bool restartRequested() const { return m_restart; }

signals:
    void contentChanged(); // themes, templates ... may have changed

private:
    void refresh();
    void updateButtons();
    void installFromFile();

    QTreeWidget *m_parts;  // the parts of the program: a tick each, none can be removed
    QWidget *m_othersBox;  // add-ons by other people, with "Remove Add-on"
    QTreeWidget *m_addons;
    QTreeWidgetItem *selectedAddon() const;
    QTextBrowser *m_details;
    QPushButton *m_removeAddon;
    QLabel *m_restartHint;
    bool m_restart = false;
    bool m_updating = false;
};

} // namespace qb
