// Other apps of the tablet (Android 0.106.0): Format > Bibliography/Citations... starts the citation manager the writer chose,
// which on Android is an app named by its package (on Linux and Windows a program, started by the window itself). The Java side:
// packaging/android/package/src/io/github/shelin_boop/quillbinder/Apps.java. On the desktop there are none of these.
#pragma once

#include <QList>
#include <QString>

namespace qb {
namespace otherapps {

struct App {
    QString name;      // as Android's app list shows it
    QString package;   // e.g. "org.zotero.android"
};

// the apps a writer can start (Android's app list, this program left out), by name; empty on the desktop
QList<App> launchable();
// starts the app of this package in a task of its own; false when the tablet has no such app (always false on the desktop)
bool start(const QString &package);

} // namespace otherapps
} // namespace qb
