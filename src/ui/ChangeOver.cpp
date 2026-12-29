#include "ui/ChangeOver.h"

#include "core/Backup.h"
#include "core/OldVersion.h"
#include "core/PathSafety.h"
#include "core/Project.h"
#include "core/TestSwitches.h"
#include "core/collab/KeyAccess.h"
#include "core/collab/PathClass.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Vault.h"
#include "text/TextUtil.h"
#include "ui/AppSettings.h"
#include "ui/HintLabel.h"
#include "ui/LiveSyncControl.h"
#include "ui/MainWindow.h"
#include "ui/ProjectCryptoUi.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QSet>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace qb {
namespace changeover {

namespace pk = crypto::projectkeys;
using collab::KeyAccess;

Hooks &hooks()
{
    static Hooks h;
    return h;
}

bool isWanted(const Project *p)
{
    if (!p || !crypto::available())
        return false;
    const crypto::ProjectSettings s = crypto::settingsOf(p->folderPath());
    return (s.encryptedProject || s.encryptedBackups) && s.keySet.isEmpty() && s.converting.isEmpty() && !s.unreadable;
}

namespace {

// the files that say the same on every device, without the keys
QStringList sharedFiles(const QString &folder)
{
    QStringList l;
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString rel = it.next().mid(folder.size() + 1);
        const collab::PathKind k = collab::classify(rel).kind;
        if (k != collab::PathKind::DeviceLocal && k != collab::PathKind::Internal && k != collab::PathKind::Marker && k != collab::PathKind::Derived && !pk::isKeyFile(rel))
            l << rel;
    }
    l.sort();
    return l;
}

} // namespace

Counts countsOf(const QString &where)
{
    Counts c;
    const QString folder = QDir::cleanPath(where);
    const vault::Scope scope(folder);
    for (const QString &rel : sharedFiles(folder))
        if (collab::classify(rel).kind == collab::PathKind::Text) {
            QByteArray b;
            if (!vault::readFile(folder + QLatin1Char('/') + rel, &b))
                continue;
            ++c.documents;
            c.words += text::countWords(QString::fromUtf8(b));
        }
    return c;
}

QString compare(const QString &one, const QString &other, const std::function<bool(int, int)> &progress, const QStringList &except)
{
    const QString a = QDir::cleanPath(one), b = QDir::cleanPath(other);
    const vault::Scope scopeA(a), scopeB(b);
    QStringList here = sharedFiles(a), there = sharedFiles(b);
    for (const QString &rel : except)
        here.removeAll(rel), there.removeAll(rel);
    if (here != there) {
        const QSet<QString> x(here.begin(), here.end()), y(there.begin(), there.end());
        const QStringList only = (x - y).values() + (y - x).values();
        return Window::tr("One of the two has a file that the other one does not have: %1").arg(only.value(0));
    }
    for (int i = 0; i < here.size(); ++i) {
        if (progress && !progress(i, int(here.size())))
            return Window::tr("It was stopped.");
        QByteArray x, y;
        QString why;
        if (!vault::readFile(a + QLatin1Char('/') + here.at(i), &x, &why) || !vault::readFile(b + QLatin1Char('/') + here.at(i), &y, &why))
            return Window::tr("The file %1 could not be read: %2").arg(here.at(i), why);
        if (x != y)
            return Window::tr("The file %1 is not the same.").arg(here.at(i));
    }
    return QString();
}

// ================================================================== the window

Window::Window(MainWindow *window) : QDialog(window), m_window(window)
{
    setObjectName(QStringLiteral("changeOver"));
    Project *p = window->project();
    m_title = p->title();
    m_folder = p->folderPath();
    const crypto::ProjectSettings s = crypto::settingsOf(m_folder);
    m_files = s.encryptedProject;
    m_writer = s.recipients.writer;
    setWindowTitle(tr("Change Over \u201c%1\u201d").arg(m_title));
    if (window->liveSyncShared(p->indexPath())) {
        livesync::LiveSyncControl &c = livesync::liveSyncControl();
        m_shared = true;
        m_uuid = c.model() ? c.model()->projectOfFolder(m_folder).uuid : QString();
        m_keys = m_uuid.isEmpty() ? nullptr : c.keys();
    }

    auto *v = new QVBoxLayout(this);
    m_pages = new QStackedWidget(this);
    v->addWidget(m_pages, 1);

    // ---- what will happen
    auto *start = new QWidget(this);
    auto *sv = new QVBoxLayout(start);
    sv->setContentsMargins(0, 0, 0, 0);
    const auto text = [](QVBoxLayout *to, const QString &t, const char *name = nullptr) {
        auto *l = new QLabel(t);
        l->setWordWrap(true);
        l->setTextFormat(Qt::PlainText);
        if (name)
            l->setObjectName(QLatin1String(name));
        to->addWidget(l);
        return l;
    };
    text(sv, tr("This project was encrypted before version 0.113, with the one key that you have for everything. It opens with it as before, and you need not change it. After "
                "the change it has a key and a recovery sheet of its own: whoever can open it can open no other project with that."));
    const int mb = int(oldversion::sizeOf(m_folder) / 1000000) + 1;
    text(sv, (m_files ? tr("1. The old version is put aside, as a complete copy of the project's folder (%1 MB). A backup is made of it, opened, and compared.\n"
                           "2. You print the recovery sheet, or write it down, and type two of its words.\n"
                           "3. Every file is encrypted with the new key, and compared with the old one.\n"
                           "4. You look whether everything is there. The old version stays until you delete it yourself.")
                           .arg(QLocale().toString(mb))
                      : tr("1. A backup is made, opened, and compared.\n"
                           "2. You print the recovery sheet, or write it down, and type two of its words.\n"
                           "3. The next backups are encrypted with the new key. The project's files are not encrypted, and stay as they are.")));
    if (m_shared) {
        text(sv, tr("The project is shared. All of its devices get the new key at the same moment. Each of them has to be on now, with Quillbinder 0.113 or later. A device that you "
                    "take off the list gets no access: it asks for it when it comes back."));
        m_devices = new QTreeWidget(start);
        m_devices->setObjectName(QStringLiteral("changeOverDevices"));
        m_devices->setRootIsDecorated(false);
        m_devices->setHeaderLabels({tr("Device"), tr("Whose"), tr("State")});
        m_devices->setMinimumHeight(130);
        m_devices->setWordWrap(true); // (the state says what to do: it is never cut off)
        m_devices->setSelectionMode(QAbstractItemView::NoSelection);
        sv->addWidget(m_devices, 1);
        connect(m_devices, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it, int column) {
            if (m_filling || column != 0)
                return;
            const QString id = it->data(0, Qt::UserRole).toString();
            if (it->checkState(0) == Qt::Checked)
                m_out.remove(id);
            else
                m_out.insert(id);
            refresh();
        });
    }
    m_note = text(sv, QString(), "changeOverNote");
    hintlabel::style(m_note);
    auto *keep = text(sv, tr("Keep the USB stick with your keys and the paper with your recovery passphrase. They open every backup that was made before the change."));
    hintlabel::style(keep);
    if (!m_shared)
        sv->addStretch(1);
    m_pages->addWidget(start);

    // ---- while it happens
    auto *work = new QWidget(this);
    auto *wv = new QVBoxLayout(work);
    wv->setContentsMargins(0, 0, 0, 0);
    m_steps = text(wv, QString(), "changeOverSteps");
    m_bar = new QProgressBar(work);
    m_bar->setObjectName(QStringLiteral("changeOverBar"));
    wv->addWidget(m_bar);
    wv->addStretch(1);
    m_pages->addWidget(work);

    // ---- afterwards
    auto *done = new QWidget(this);
    auto *dv = new QVBoxLayout(done);
    dv->setContentsMargins(0, 0, 0, 0);
    m_result = text(dv, QString(), "changeOverResult");
    dv->addStretch(1);
    m_pages->addWidget(done);

    auto *buttons = new QDialogButtonBox(this);
    m_go = buttons->addButton(tr("Change Over"), QDialogButtonBox::AcceptRole);
    m_go->setObjectName(QStringLiteral("changeOverGo"));
    m_cancel = buttons->addButton(QDialogButtonBox::Cancel);
    m_cancel->setObjectName(QStringLiteral("changeOverCancel"));
    m_close = buttons->addButton(QDialogButtonBox::Close);
    m_close->setObjectName(QStringLiteral("changeOverClose"));
    m_close->hide();
    v->addWidget(buttons);
    connect(m_go, &QPushButton::clicked, this, [this] { go(); });
    connect(m_cancel, &QPushButton::clicked, this, &Window::reject);
    connect(m_close, &QPushButton::clicked, this, &QDialog::accept);
    if (m_keys) {
        connect(m_keys, &KeyAccess::membersChanged, this, [this](const QString &uuid) {
            if (uuid == m_uuid)
                refresh();
        });
        m_look.setInterval(2000);
        connect(&m_look, &QTimer::timeout, this, [this] { refresh(); });
        m_look.start();
    }
    refresh();
    resize(620, m_shared ? 540 : 360);
}

QString Window::notNow() const
{
    if (!m_window || !m_window->project())
        return tr("The project is not open any more.");
    if (!crypto::KeyRing::device().hasSecret(m_writer))
        return tr("The key of this project is not on this device: it was let in by a Quillbinder server. Change the project over on a device that has your keys.");
    if (!m_shared)
        return QString();
    if (!m_files)
        return tr("This project is shared with Live Sync, and only its backups are encrypted. Choose Stop Sharing in the menu of the Live Sync button first, change it over, and share it again.");
    if (QString why; !m_keys || !m_keys->canChange(m_uuid, &why))
        return why.isEmpty() ? ui::notConnected() : why;
    return QString();
}

void Window::refresh()
{
    if (m_running)
        return;
    QString note = notNow();
    bool ready = note.isEmpty();
    if (m_devices && m_keys && ready) {
        m_filling = true;
        const QList<KeyAccess::Member> all = m_keys->members(m_uuid);
        QHash<QString, QTreeWidgetItem *> rows;
        for (int i = m_devices->topLevelItemCount() - 1; i >= 0; --i) {
            QTreeWidgetItem *it = m_devices->topLevelItem(i);
            const QString id = it->data(0, Qt::UserRole).toString();
            if (std::any_of(all.begin(), all.end(), [&](const KeyAccess::Member &m) { return m.device == id; }))
                rows.insert(id, it);
            else
                delete it;
        }
        int missing = 0;
        for (const KeyAccess::Member &m : all) {
            QTreeWidgetItem *it = rows.value(m.device);
            if (!it) {
                it = new QTreeWidgetItem(m_devices);
                it->setData(0, Qt::UserRole, m.device);
                it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
                it->setCheckState(0, Qt::Checked);
                auto *whose = new QComboBox(m_devices);
                whose->setObjectName(QStringLiteral("whose-") + m.device);
                whose->addItem(tr("one of your own"), int(pk::Right::Own));
                whose->addItem(tr("somebody else's"), int(pk::Right::Reader));
                whose->setCurrentIndex(m.reader ? 1 : 0);
                m_devices->setItemWidget(it, 1, whose);
                it->setSizeHint(1, whose->sizeHint());
            }
            it->setText(0, m.name.isEmpty() ? tr("(no name)") : m.name);
            if (m.server && m_devices->itemWidget(it, 1)) {
                m_devices->removeItemWidget(it, 1);
                it->setText(1, tr("server"));
            }
            const bool in = !m_out.contains(m.device);
            // (the device that hosts the project puts the new keys in: it cannot be left out)
            const bool ok = m.answers && !m.unsent;
            missing += in && !ok;
            it->setText(2, !in && !m.host ? tr("taken off the list")
                           : ok           ? tr("ready")
                           : m.answers    ? tr("still sending its changes")
                           : m.there      ? tr("connected, but its Quillbinder is older than 0.113 (or it is just answering)")
                                          : tr("not there: open the project on it, or take it off the list"));
            if (!in && m.host)
                missing += 1;
        }
        m_filling = false;
        for (int c = 0; c < 2; ++c)
            m_devices->resizeColumnToContents(c);
        ready = missing == 0;
        note = missing == 0 ? tr("Every device is ready.") : missing == 1 ? tr("One device is not ready yet.") : tr("%1 devices are not ready yet.").arg(missing);
    }
    m_note->setText(note);
    m_note->setVisible(!note.isEmpty());
    m_go->setEnabled(ready);
}

QList<QPair<crypto::ServerKey, pk::Right>> Window::others(QStringList *servers) const
{
    QList<QPair<crypto::ServerKey, pk::Right>> l;
    if (!m_keys || !m_devices)
        return l;
    QHash<QString, pk::Right> chosen;
    for (int i = 0; i < m_devices->topLevelItemCount(); ++i) {
        QTreeWidgetItem *it = m_devices->topLevelItem(i);
        const auto *whose = qobject_cast<QComboBox *>(m_devices->itemWidget(it, 1));
        chosen.insert(it->data(0, Qt::UserRole).toString(), whose ? pk::Right(whose->currentData().toInt()) : pk::Right::Server);
    }
    for (const KeyAccess::Member &m : m_keys->members(m_uuid)) {
        if (m_out.contains(m.device) || !m.answers)
            continue;
        l << qMakePair(m.card, m.server ? pk::Right::Server : chosen.value(m.device, pk::Right::Reader));
        if (m.server && servers)
            *servers << m.device;
    }
    return l;
}

// The list of the steps, with a mark for each one that is done
void Window::step(const char *name, const QString &text)
{
    if (!m_done.isEmpty() || !m_now.isEmpty())
        m_done << m_now;
    m_now = text;
    QStringList l;
    for (const QString &d : std::as_const(m_done))
        if (!d.isEmpty())
            l << QStringLiteral("\u2713 ") + d;
    if (!m_now.isEmpty())
        l << QStringLiteral("\u2022 ") + m_now;
    m_steps->setText(l.join(QLatin1Char('\n')));
    m_bar->setRange(0, 0);
    if (hooks().step)
        hooks().step(QLatin1String(name));
    QApplication::processEvents();
}

bool Window::progress(int done, int total)
{
    m_bar->setRange(0, qMax(1, total));
    m_bar->setValue(done);
    QApplication::processEvents(QEventLoop::AllEvents, 20);
    return !m_stop;
}

void Window::finish(const QString &text)
{
    m_running = false;
    m_result->setText(text);
    m_pages->setCurrentIndex(2);
    m_go->hide();
    m_cancel->hide();
    m_close->show();
    m_close->setDefault(true);
    // (the text has the names of two folders: the window is as tall as it needs, or its last lines would be cut off; the button Close takes
    // its place first, or it would come out of the text's afterwards)
    QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
    layout()->activate();
    if (const int more = m_result->heightForWidth(m_pages->width()) - m_pages->height(); more > 0) {
        const QRect room = screen()->availableGeometry();
        const int now = height(), wanted = qMin(now + more, room.height() - (frameGeometry().height() - now));
        resize(width(), wanted);
        move(x(), qMax(room.top(), y() - (wanted - now) / 2));
    }
    if (hooks().finished) {
        hooks().finished(text);
        QMetaObject::invokeMethod(this, &QDialog::accept, Qt::QueuedConnection);
    }
}

void Window::reject()
{
    if (!m_running)
        return QDialog::reject();
    m_stop = true; // (looked at between two files; not once the new keys are on their way)
    m_cancel->setEnabled(false);
}

bool Window::waitFor(const std::function<bool()> &there, int ms)
{
    QElapsedTimer t;
    t.start();
    QEventLoop loop;
    QTimer tick;
    connect(&tick, &QTimer::timeout, &loop, [&] {
        if (there() || m_stop || t.elapsed() > ms)
            loop.quit();
    });
    tick.start(100);
    if (!there())
        loop.exec();
    return there();
}

// A backup of the old version, in the backup folder like every other one; then it is unpacked beside the program's work files and compared
QString Window::backUp(const QString &from, QString *zip)
{
    Project *p = m_window->project();
    const AppSettings &as = AppSettings::instance();
    QString why;
    bool waiting = false;
    backup::FrozenView frozen;
    frozen.folder = from;
    frozen.keepAlive = [this] { QApplication::processEvents(QEventLoop::AllEvents, 10); };
    frozen.quiet = true;
    // (keep 0: no older backup is deleted for this one)
    const bool ok = backup::backupProject(p, as.backupDir, 0, zip, &why, backup::Where::BackupFolder, &waiting, nullptr, from.isEmpty() ? nullptr : &frozen);
    if ((!ok && !waiting) || !why.isEmpty())
        return why.isEmpty() ? tr("The backup could not be made.") : why;
    const QString work = backup::workDirectory();
    QDir().mkpath(work);
    QTemporaryDir place(work + QStringLiteral("/change-over-XXXXXX"));
    QString file;
    if (!place.isValid())
        return tr("There is no room to try out the backup: %1").arg(place.errorString());
    const QString restored = backup::restore(*zip, place.path(), &file, &why);
    if (restored.isEmpty())
        return why.isEmpty() ? tr("The backup could not be opened.") : why;
    // (a restored project gets a number of its own for its backups: a file of the settings)
    why = file.isEmpty() ? tr("The backup could not be opened.")
                         : compare(from.isEmpty() ? m_folder : from, QFileInfo(file).absolutePath(), [this](int d, int t) { return progress(d, t); }, {QStringLiteral("settings/backup-id.txt")});
    pathsafety::removeTree(restored);
    return why.isEmpty() ? QString() : tr("The backup is not the same as the project. %1").arg(why);
}

void Window::go()
{
    Project *p = m_window->project();
    if (m_running || !p)
        return;
    const QString what = windowTitle();
    if (!ui::unlockForFolder(this, m_folder, what)
        || !ui::unlockKey(this, m_writer, what, tr("The old key signs the new one, so that every device that knows the project with the old key goes by the new one. Enter its passphrase."), true))
        return;
    // Who gets the new keys, and which servers keep the old version, is settled now, while the window shows every device as ready: what a device said of
    // itself counts for 12 seconds, and the old version's copy and the backup of a large project take longer (every device was left out without a word then).
    QStringList servers;
    const auto all = others(&servers);
    int listed = 0;
    for (int i = 0; m_devices && i < m_devices->topLevelItemCount(); ++i)
        listed += !m_out.contains(m_devices->topLevelItem(i)->data(0, Qt::UserRole).toString());
    if (all.size() < listed)
        return refresh(); // (one of them has just gone: the window says so)
    m_running = true;
    m_stop = false;
    m_look.stop();
    m_pages->setCurrentIndex(1);
    m_go->setEnabled(false);
    m_cancel->setEnabled(true);

    QString why, old, zip;
    pk::Created keys;
    const auto stopped = [&](QString reason) { // nothing of the project was changed
        if (QString left; !old.isEmpty() && !oldversion::remove(old, &left))
            reason += (reason.isEmpty() ? QString() : QStringLiteral("\n\n")) + left;
        if (!keys.set.isEmpty())
            pk::forget(keys.set);
        finish(tr("The project was not changed over. It has its old key still, and everything is as it was.") + (reason.isEmpty() ? QString() : QStringLiteral("\n\n") + reason));
    };
    const QString id = backup::projectId(p), title = p->title();
    if (!p->save(&why))
        return stopped(why);
    if (m_shared && !waitFor([this] { return m_keys && m_keys->isSent(m_uuid); }, 30000))
        return stopped(tr("This device still has changes that are not with the others. Try again when the Live Sync button says that everything is up to date."));

    // 1. the old version, and a backup of it
    Counts before;
    if (m_files) {
        step("copy", tr("The old version is put aside"));
        const QString place = oldversion::placeBeside(m_folder);
        if (!oldversion::putAside(m_folder, place, [this](int d, int t) { return progress(d, t); }, &why))
            return stopped(why);
        old = place;
        before = countsOf(old);
    }
    step("backup", tr("A backup is made, opened, and compared"));
    if (why = backUp(old, &zip); !why.isEmpty())
        return stopped(why);
    for (const QString &server : std::as_const(servers)) {
        step("server", tr("The server puts its copy of the old version aside"));
        bool answered = false, ok = false;
        QObject here;
        connect(m_keys, &KeyAccess::oldVersionKept, &here, [&](const QString &uuid, const QString &device, bool good, const QString &reason) {
            if (uuid == m_uuid && device == server) {
                answered = true;
                ok = good;
                why = reason;
            }
        });
        if (!m_keys->keepOldVersion(m_uuid, server, &why))
            return stopped(why);
        if (!waitFor([&] { return answered; }, 60 * 60 * 1000) || !ok)
            return stopped(answered ? tr("The server could not put the old version aside: %1").arg(why) : QString());
    }
    if (m_stop)
        return stopped(QString());

    // 2. the new keys and their sheet
    step("sheet", tr("The recovery sheet"));
    if (!ui::makeKeys(this, title, id, &keys, &why, [&] { return pk::createFrom(m_writer, id, title, all); }))
        return stopped(why);

    // 3. every file anew
    step("keys", m_files ? tr("Every file is encrypted with the new key, and compared") : tr("The project gets its new key"));
    if (m_stop)
        return stopped(QString());
    m_cancel->setEnabled(false);
    pk::setPlace(keys.set, title, m_folder);
    if (!old.isEmpty())
        pk::setOldVersion(keys.set, old); // (from here on the old version is the writer's: it goes only when the writer deletes it)
    bool ok = false;
    // (the old version stays open meanwhile: a passphrase that is not kept on this device is forgotten with the last encrypted project that closes)
    const vault::Scope hold(old.isEmpty() ? m_folder : old);
    if (m_shared) {
        // (somebody may have been switched off meanwhile: the others would get the key, and that one would have to ask for it)
        bool answered = false;
        QObject here;
        connect(m_keys, &KeyAccess::changed, &here, [&](const QString &uuid, bool good, const QString &reason) {
            if (uuid == m_uuid) {
                answered = true;
                ok = good;
                why = reason;
            }
        });
        if (m_keys->changeOver(m_uuid, keys, &why))
            waitFor([&] { return answered; }, 120000);
        // (the answer can get lost: what counts is what the project says)
        ok = waitFor([this, &keys] { return crypto::settingsOf(m_folder).keySet == keys.set; }, answered && !ok ? 100 : 30000);
        if (!ok) {
            pk::setOldVersion(keys.set, QString());
            return stopped(why.isEmpty() ? ui::notConnected() : why);
        }
    } else {
        ok = ui::withClosedProject(m_window, tr("Encrypting the project's files with the new key..."),
                                   [&](const crypto::Progress &tell, QString *) {
                                       if (!crypto::changeKeys(m_folder, keys.recipients, keys.files, tell, &why, keys.set))
                                           return false;
                                       if (old.isEmpty())
                                           return true;
                                       step("compare", tr("The new version is compared with the old one"));
                                       why = compare(old, m_folder, [this](int d, int t) { return progress(d, t), true; });
                                       return why.isEmpty();
                                   },
                                   &why);
        const crypto::ProjectSettings now = crypto::settingsOf(m_folder);
        if (!ok && now.keySet.isEmpty()) {
            pk::setOldVersion(keys.set, QString());
            return stopped(why);
        }
        if (!ok && now.converting.isEmpty()) // (every file has the new key, but one does not say what it said before)
            return finish(tr("The project has its new key, but it is not the same as the old version. %1\n\nNothing is lost: the old version is complete, in the folder\n%2\n\nKeep it, and go on "
                             "writing in the old version until you know what the difference is.")
                              .arg(why, QDir::toNativeSeparators(old)));
        if (!ok)
            return finish(tr("The change is not finished. %1\n\nNothing is lost: the old version is complete, in the folder\n%2\n\nQuillbinder goes on with the change when you open the project "
                             "the next time.")
                              .arg(why, QDir::toNativeSeparators(old)));
    }
    m_changed = true;

    // 4. the writer looks
    QString result = tr("The project has a key and a recovery sheet (%1) of its own now.").arg(keys.sheet);
    if (m_files) {
        const Counts now = countsOf(m_folder);
        const auto n = [](qint64 x) { return QLocale().toString(x); };
        result += QStringLiteral("\n\n") + tr("Before: %1 documents with text, %2 words\nNow: %3 documents with text, %4 words").arg(n(before.documents), n(before.words), n(now.documents), n(now.words));
        if (m_shared)
            result += QStringLiteral("\n\n") + tr("The files are being encrypted with the new key in the background, by the device that hosts the project. Everybody can go on writing.");
        result += QStringLiteral("\n\n") + tr("Open a few of your texts now, and look whether everything is there. The old version is still there as well:\n%1\nDelete it when you are sure, under File > "
                                              "Options > Encryption.")
                                               .arg(QDir::toNativeSeparators(old));
        if (!servers.isEmpty())
            result += QStringLiteral(" ") + tr("The server keeps one, too: it is deleted on the server's page.");
    }
    result += QStringLiteral("\n\n") + tr("The backup of the old version is in this folder:\n%1").arg(QDir::toNativeSeparators(QFileInfo(zip).absolutePath())) + QLatin1Char('\n')
              + tr("Backups from before the change open with your old keys: keep the USB stick and the paper.");
    finish(result);
}

bool run(MainWindow *window)
{
    if (!window || !isWanted(window->project()))
        return false;
    Window w(window);
    if (hooks().start) {
        QTimer::singleShot(0, &w, [&w] { w.startByItself(); });
        w.exec();
    } else {
        w.exec();
    }
    return w.changed();
}

// (a suite: as soon as every device is ready)
void Window::startByItself()
{
    if (!hooks().start())
        return QDialog::reject();
    if (!waitFor([this] { return m_go->isEnabled(); }, 60000)) {
        finish(m_note->text());
        return;
    }
    go();
}

} // namespace changeover
} // namespace qb
