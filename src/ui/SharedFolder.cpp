#include "SharedFolder.h"

#include "LiveSyncDialogs.h"
#include "core/PathSafety.h"
#include "core/SyncSafety.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/Vault.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSettings>

namespace qb {
namespace livesync {

namespace {
QString say(const char *text) { return QCoreApplication::translate("LiveSync", text); }
const QString kReplica = QStringLiteral("/livesync-replica.json");
const QString kToldKey = QStringLiteral("livesync/syncedFolderTold");

QString uuidIn(const QString &file)
{
    QByteArray raw;
    return vault::readFile(file, &raw) ? QJsonDocument::fromJson(raw).object().value(QStringLiteral("p")).toString() : QString();
}
QString shown(const QString &folder) { return QDir::toNativeSeparators(folder); }

// how a shared project gets out of a sync program's folder; the same way for the device that shares and for one that joined
QString wayOut()
{
    return say(QT_TRANSLATE_NOOP("LiveSync", "The way out: wait until Live Sync says \"Everything sent\" and quit the program. Move the project's folder to a place that no other "
                                             "program keeps in step, and open it there. You are asked whether to go on sharing it from the new place."));
}
}

Elsewhere elsewhere(const QString &dir, const QString &folder, collab::RegistryEntry *entry)
{
    const bool joined = QFileInfo::exists(folder + kReplica);
    const QString state = folder + QStringLiteral("/livesync/state.json");
    if (!joined && !QFileInfo::exists(state))
        return Elsewhere::No;
    const collab::Registry reg(dir);
    if (reg.findByFolder(folder))
        return Elsewhere::No;
    QString uuid;
    {
        vault::Scope encrypted(folder);
        uuid = joined ? uuidIn(folder + kReplica) : QString();
        if (uuid.isEmpty())
            uuid = uuidIn(state);
    }
    if (uuid.isEmpty())
        return Elsewhere::No;
    collab::RegistryEntry e;
    if (!reg.find(uuid, &e)) // (what a device that shared it left behind is asked about when it is shared again: earlierSharingFlow)
        return joined && !QFileInfo::exists(state) ? Elsewhere::Unknown : Elsewhere::No;
    if (e.stopped) // (the writer left it, or it is not shared any more: a project of its own)
        return Elsewhere::No;
    if (entry)
        *entry = e;
    return syncsafe::projectFileIn(e.folder).isEmpty() ? Elsewhere::Moved : Elsewhere::Copy;
}

OpenAs askElsewhere(QWidget *parent, const QString &dir, const QString &folder, QString *other)
{
    collab::RegistryEntry e;
    const Elsewhere where = elsewhere(dir, folder, &e);
    if (where == Elsewhere::No)
        return OpenAs::Here;
    if (where == Elsewhere::Copy && pathsafety::realPath(folder).compare(pathsafety::realPath(e.folder), Qt::CaseInsensitive) == 0) {
        *other = e.folder; // (Windows: the shared folder itself under another name, through a link or by the letter of a mapped drive)
        return OpenAs::OtherFolder;
    }
    QMessageBox box(QMessageBox::Question, QString(), QString(), QMessageBox::NoButton, parent);
    box.setObjectName(QStringLiteral("sharedElsewhere"));
    QPushButton *goOn = nullptr;
    QCheckBox *never = nullptr;
    if (where == Elsewhere::Moved) {
        box.setWindowTitle(say(QT_TRANSLATE_NOOP("LiveSync", "The Folder of a Shared Project Was Moved")));
        box.setText(say(QT_TRANSLATE_NOOP("LiveSync", "Live Sync shares \"%1\" with your other devices from the folder\n%2\nThe project is not there any more. Go on sharing it from here?\n%3"))
                        .arg(e.title, shown(e.folder), shown(folder)));
        box.setInformativeText(say(QT_TRANSLATE_NOOP("LiveSync", "If that folder is on a drive that is not connected now, press Cancel and connect the drive. With Open Without Live Sync, what you "
                                                                 "write here does not reach the other devices.")));
        goOn = box.addButton(say(QT_TRANSLATE_NOOP("LiveSync", "Go On Sharing From Here")), QMessageBox::AcceptRole);
    } else if (where == Elsewhere::Copy) {
        box.setWindowTitle(say(QT_TRANSLATE_NOOP("LiveSync", "A Copy of a Shared Project")));
        box.setText(say(QT_TRANSLATE_NOOP("LiveSync", "This folder is a copy of \"%1\". Live Sync shares the one in the folder\n%2\nWhat you write in this copy does not reach the other devices."))
                        .arg(e.title, shown(e.folder)));
        goOn = box.addButton(say(QT_TRANSLATE_NOOP("LiveSync", "Open the Shared Project")), QMessageBox::AcceptRole);
    } else {
        box.setWindowTitle(say(QT_TRANSLATE_NOOP("LiveSync", "This Copy Is Not Shared")));
        box.setText(say(QT_TRANSLATE_NOOP("LiveSync", "This folder was the copy of a project that another device shares, but Live Sync on this device does not know it. What you write here does "
                                                      "not reach the other devices.")));
        box.setInformativeText(say(QT_TRANSLATE_NOOP("LiveSync", "To work on the shared project, press Cancel and choose Join a Project... in the menu of the Live Sync button.")));
    }
    if (where != Elsewhere::Moved) {
        never = new QCheckBox(say(QT_TRANSLATE_NOOP("LiveSync", "It is a project of its own now: do not ask again")), &box);
        never->setObjectName(QStringLiteral("sharedElsewhereNever"));
        box.setCheckBox(never);
    }
    QPushButton *open = box.addButton(where == Elsewhere::Unknown ? say(QT_TRANSLATE_NOOP("LiveSync", "Open")) : say(QT_TRANSLATE_NOOP("LiveSync", "Open Without Live Sync")),
                                      QMessageBox::DestructiveRole);
    if (goOn)
        goOn->setObjectName(QStringLiteral("sharedElsewhereGoOn"));
    open->setObjectName(QStringLiteral("sharedElsewhereOpen"));
    QPushButton *cancel = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(goOn ? goOn : open);
    box.setEscapeButton(cancel);
    box.exec();
    if (box.clickedButton() == open) {
        if (never && never->isChecked()) {
            // (put aside, not deleted: where Service::putEarlierSharingAside puts what an earlier sharing left)
            const QString aside = folder + QStringLiteral("/livesync-local/earlier/") + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd-HHmmss"));
            QDir().mkpath(folder + QStringLiteral("/livesync-local/earlier"));
            QDir().rename(folder + QStringLiteral("/livesync"), aside);
            QDir().mkpath(aside);
            QFile::rename(folder + kReplica, aside + kReplica);
        }
        return OpenAs::Here;
    }
    if (!goOn || box.clickedButton() != goOn)
        return OpenAs::Cancel;
    if (where == Elsewhere::Copy) {
        *other = e.folder;
        return OpenAs::OtherFolder;
    }
    QString why;
    collab::Registry reg(dir);
    if (reg.find(e.uuid, &e)) {
        e.folder = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
        if (reg.upsert(e, &why))
            return OpenAs::Shared; // (the service sees it when the window attaches: Service::windowAttach)
    }
    QMessageBox::warning(parent, box.windowTitle(), say(QT_TRANSLATE_NOOP("LiveSync", "The new place could not be noted: %1")).arg(why));
    return OpenAs::Cancel;
}

bool syncedFolderFlow(QWidget *parent, const QString &folder)
{
    const QString program = crypto::keyfolder::syncProgramIn(folder);
    if (program.isEmpty())
        return true;
    return confirmAction(parent, say(QT_TRANSLATE_NOOP("LiveSync", "The Project Lies in a Folder of %1")).arg(program),
                         say(QT_TRANSLATE_NOOP("LiveSync", "%1 keeps this folder in step with other computers, and Live Sync would do the same with the same files. An older file can come back that "
                                                           "way, and copies with odd names gather in the project. Better quit the program, move the project's folder to a place that %1 does not "
                                                           "look after, open it there, and share it then."))
                             .arg(program),
                         say(QT_TRANSLATE_NOOP("LiveSync", "Share It Here Anyway")));
}

void tellSyncedFolder(QWidget *parent, const QString &folder, const QString &title, const QString &uuid, const QString &what)
{
    const QString program = crypto::keyfolder::syncProgramIn(folder);
    if (what.isEmpty() && program.isEmpty())
        return;
    const QString key = uuid + QLatin1Char(' ') + folder;
    if (QSettings().value(kToldKey).toStringList().contains(key))
        return;
    if (auto *old = parent->findChild<QMessageBox *>(QStringLiteral("syncedFolder"))) {
        if (what.isEmpty())
            return;
        old->close(); // (what happened just now is the news)
    }
    QString text = what;
    if (!program.isEmpty()) {
        if (!text.isEmpty())
            text += QStringLiteral("\n\n");
        text += say(QT_TRANSLATE_NOOP("LiveSync", "\"%1\" is shared with Live Sync, and its folder also lies in one that %2 keeps in step:\n%3\nTwo programs that do the same with the same files get in "
                                                  "each other's way. Live Sync keeps the newest text, but older files and copies with odd names can turn up in the folder."))
                    .arg(title, program, shown(folder));
    }
    auto *box = new QMessageBox(QMessageBox::Information, say(QT_TRANSLATE_NOOP("LiveSync", "A Shared Project in a Synced Folder")), text, QMessageBox::Ok, parent);
    box->setObjectName(QStringLiteral("syncedFolder"));
    box->setInformativeText(wayOut());
    auto *never = new QCheckBox(say(QT_TRANSLATE_NOOP("LiveSync", "Do not show this again for this project")), box);
    never->setObjectName(QStringLiteral("syncedFolderNever"));
    box->setCheckBox(never);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setModal(false);
    QObject::connect(box, &QMessageBox::finished, box, [never, key] {
        if (!never->isChecked())
            return;
        QSettings s;
        QStringList told = s.value(kToldKey).toStringList();
        told << key;
        s.setValue(kToldKey, told);
    });
    box->show();
}

} // namespace livesync
} // namespace qb
