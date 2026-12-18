#include "ui/UninstallDialog.h"

#include "AppInfo.h"
#include "core/Paths.h"
#include "core/Project.h"
#include "core/collab/LocalLink.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "ui/AppSettings.h"
#include "ui/JoinLinks.h"
#include "ui/LiveSyncControl.h"
#include "ui/MainWindow.h"
#include "ui/MainWindowLiveSync.h"
#include "ui/SecretPlace.h"
#ifndef Q_OS_WIN
#include "ui/AppMenuEntry.h"
#else
#include "ui/WinShell.h"
#endif

#include <QCheckBox>
#include <QDate>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

#include <cstdio>
#include <cstdlib>
#include <mutex>

namespace qb {

static QString native(const QString &p) { return QDir::toNativeSeparators(p); }

UninstallDialog::UninstallDialog(const uninstall::Plan &plan, bool hasKeys, QWidget *parent)
    : QDialog(parent), m_plan(plan), m_hasKeys(hasKeys)
{
    setObjectName(QStringLiteral("uninstallDialog"));
    setWindowTitle(tr("Uninstall %1").arg(QLatin1String(QB_APP_NAME)));
    auto *lay = new QVBoxLayout(this);
#ifdef Q_OS_WIN
    // Windows 0.104.0 (item 235): the Start menu entry, the desktop shortcut, the file types, the invitation links and the folder
    auto *intro = new QLabel(tr("This removes %1 and everything it put on this computer: its settings and profiles, your own themes, "
                                "layouts and templates, the add-ons and built-in parts, the AI models and engines, the dictionaries, "
                                "the handwriting data, Live Sync's data and its secrets in Windows' Credential Manager, the crash "
                                "reports, the Start menu entry, the desktop shortcut, the file types and the invitation links it "
                                "registered, and last the program folder with the program itself.").arg(QLatin1String(QB_APP_NAME)), this);
#else
    auto *intro = new QLabel(tr("This removes %1 and everything it put on this computer: its settings and profiles, your own themes, "
                                "layouts and templates, the add-ons and built-in parts, the AI models and engines, the dictionaries, "
                                "the handwriting data, Live Sync's data and its secrets in the key store, the caches and crash "
                                "reports, the entry in the application menu and the file types it registered, and last the program "
                                "file itself.").arg(QLatin1String(QB_APP_NAME)), this);
#endif
    intro->setWordWrap(true);
    lay->addWidget(intro);
    m_list = new QLabel(this);
    m_list->setObjectName(QStringLiteral("uninstallList"));
    m_list->setWordWrap(true);
    m_list->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QStringList stays;
    for (const QString &k : plan.keep)
        if (QFileInfo::exists(k))
            stays << QStringLiteral("• ") + native(k).toHtmlEscaped();
    QString text = tr("<b>Stays:</b> every project (also the welcome project and the working copies of Scrivener projects), the "
                      "backups, the emergency copies of texts, the fonts you added with Format > Font, and what the system keeps of its "
                      "own (its list of recent files, its log, crash dumps).");
    if (!stays.isEmpty())
        text += QStringLiteral("<br>") + stays.join(QStringLiteral("<br>"));
    if (!plan.program.isEmpty())
        text += QStringLiteral("<br><br>") + tr("<b>The program file:</b> %1").arg(native(plan.program).toHtmlEscaped());
#ifdef Q_OS_WIN
    if (!uninstall::programFolder(plan).isEmpty())
        text += QStringLiteral("<br><br>") + tr("<b>The program folder:</b> %1. What is still in use goes a few seconds after the "
                                                "program has ended; the places above that stay remain in it.")
                                                 .arg(native(uninstall::programFolder(plan)).toHtmlEscaped());
    else
        text += QStringLiteral("<br><br>") + tr("The program folder itself stays: delete it after the program has ended.");
#endif
    m_list->setText(text);
    auto *scroll = new QScrollArea(this);
    scroll->setWidget(m_list);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    lay->addWidget(scroll, 1);
    // 0.109.0 (item 381): the writer's own work among what goes, named, with a copy offered
    const QStringList own = ownFiles();
    if (!own.isEmpty()) {
        QStringList shown;
        for (const QString &f : own)
            shown << QStringLiteral("• ") + native(f).toHtmlEscaped();
        auto *ownLabel = new QLabel(tr("<b>Your own files that go too:</b> your personal dictionary (the words you added to the "
                                       "spelling check) and the compile formats you made. Save a copy of them first if you want "
                                       "to keep them:<br>%1").arg(shown.join(QStringLiteral("<br>"))), this);
        ownLabel->setObjectName(QStringLiteral("uninstallOwn"));
        ownLabel->setWordWrap(true);
        ownLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        lay->addWidget(ownLabel);
        auto *copy = new QPushButton(tr("Save a Copy..."), this);
        copy->setObjectName(QStringLiteral("uninstallSaveOwn"));
        connect(copy, &QPushButton::clicked, this, [this] {
            const QString parent = QFileDialog::getExistingDirectory(this, tr("Save a Copy Into"), QDir::homePath());
            if (parent.isEmpty())
                return;
            QString made;
            if (copyOwnFiles(parent, &made))
                QMessageBox::information(this, windowTitle(), tr("Your files were copied into %1.").arg(native(made)));
            else
                QMessageBox::warning(this, windowTitle(), tr("Your files could not all be copied into %1.").arg(native(parent)));
        });
        auto *row = new QHBoxLayout;
        row->addWidget(copy);
        row->addStretch(1);
        lay->addLayout(row);
    }
    m_keys = new QLabel(this);
    m_keys->setObjectName(QStringLiteral("uninstallKeys"));
    m_keys->setWordWrap(true);
    m_save = new QPushButton(tr("Save Keys..."), this);
    m_save->setObjectName(QStringLiteral("uninstallSaveKeys"));
    m_noCopy = new QCheckBox(tr("I have a copy of my keys, or I do not need them"), this);
    m_noCopy->setObjectName(QStringLiteral("uninstallNoCopy"));
    if (m_hasKeys) {
        m_keys->setText(tr("Your encryption keys are on this computer, and they are removed too. Without a copy of them, encrypted "
                           "projects and encrypted backups cannot be opened any more. Save them first into a folder that is not on this "
                           "computer only (a USB stick, for example)."));
        lay->addWidget(m_keys);
        auto *row = new QHBoxLayout;
        row->addWidget(m_save);
        row->addWidget(m_noCopy, 1);
        lay->addLayout(row);
    } else {
        m_keys->hide();
        m_save->hide();
        m_noCopy->hide();
    }
    connect(m_save, &QPushButton::clicked, this, &UninstallDialog::saveKeys);
    connect(m_noCopy, &QCheckBox::toggled, this, &UninstallDialog::update);
    auto *box = new QDialogButtonBox(this);
    m_run = box->addButton(tr("Uninstall"), QDialogButtonBox::DestructiveRole);
    m_run->setObjectName(QStringLiteral("uninstallRun"));
    QPushButton *cancel = box->addButton(QDialogButtonBox::Cancel);
    cancel->setDefault(true);
    connect(m_run, &QPushButton::clicked, this, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    lay->addWidget(box);
    // 0.109.0 (item 381): as high as what it says (the list of what stays scrolls when it is long), with no empty bands
    m_list->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    const int width = fontMetrics().averageCharWidth() * 90;
    const int inner = width - lay->contentsMargins().left() - lay->contentsMargins().right();
    scroll->setFixedHeight(qMin(m_list->heightForWidth(inner - 2) + 4, fontMetrics().height() * 14));
    lay->setStretchFactor(scroll, 0);
    lay->insertStretch(lay->indexOf(box), 1);
    resize(width, qMax(lay->totalHeightForWidth(width), fontMetrics().height() * 12));
    update();
}

QString UninstallDialog::listText() const { return m_list->text(); }

QStringList UninstallDialog::ownFiles()
{
    QStringList out;
    const QString dict = dataDir() + QLatin1String("/personal-dictionary.txt");
    if (QFileInfo(dict).isFile() && QFileInfo(dict).size() > 0)
        out << dict;
    const QString formats = dataDir() + QLatin1String("/CompileFormats");
    for (const QFileInfo &f : QDir(formats).entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name))
        out << f.absoluteFilePath();
    return out;
}

bool UninstallDialog::copyOwnFiles(const QString &intoFolder, QString *madeFolder)
{
    QString target = QDir(intoFolder).filePath(tr("%1 personal files %2").arg(QLatin1String(QB_APP_NAME), QDate::currentDate().toString(Qt::ISODate)));
    for (int n = 2; QFileInfo::exists(target); ++n)
        target = QDir(intoFolder).filePath(tr("%1 personal files %2 (%3)").arg(QLatin1String(QB_APP_NAME), QDate::currentDate().toString(Qt::ISODate)).arg(n));
    if (!QDir().mkpath(target + QLatin1String("/CompileFormats")))
        return false;
    bool ok = true;
    for (const QString &f : ownFiles()) {
        const bool format = QFileInfo(f).absolutePath() == QFileInfo(dataDir() + QLatin1String("/CompileFormats")).absoluteFilePath();
        const QString to = (format ? target + QLatin1String("/CompileFormats/") : target + QLatin1Char('/')) + QFileInfo(f).fileName();
        ok = QFile::copy(f, to) && ok;
    }
    if (madeFolder)
        *madeFolder = target;
    return ok;
}

bool UninstallDialog::keysHandled() const { return !m_hasKeys || m_saved || m_noCopy->isChecked(); }

void UninstallDialog::update() { m_run->setEnabled(keysHandled()); }

void UninstallDialog::saveKeys()
{
    const QString parent = QFileDialog::getExistingDirectory(this, tr("Save Keys Into"), QDir::homePath());
    if (parent.isEmpty())
        return;
    crypto::keyfolder::Written w;
    {
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        w = crypto::keyfolder::exportKeys(crypto::KeyRing::device(), crypto::keyfolder::roles(), parent, QDate::currentDate());
    }
    if (!w.ok) {
        QMessageBox::warning(this, windowTitle(), tr("The keys could not be saved:\n%1").arg(w.error));
        return;
    }
    m_saved = true;
    m_keys->setText(tr("Your keys were saved into %1. Keep that folder somewhere safe.").arg(native(w.folder)));
    update();
}

namespace uninstallui {

QStringList keptPlaces(MainWindow *w)
{
    const AppSettings &s = AppSettings::instance();
    QStringList keep;
    if (!s.backupDir.isEmpty())
        keep << s.backupDir;
    if (!s.welcomeFolder.isEmpty())
        keep << s.welcomeFolder;
    if (w && w->project())
        keep << w->project()->folderPath();
    return keep;
}

bool hasKeys()
{
    std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
    for (const crypto::KeyInfo &k : crypto::KeyRing::device().keys())
        if (k.secret)
            return true;
    return false;
}

// what the program wrote into the system's own places for this user: Linux the application menu's entry, Windows the Start menu
// entry, the desktop shortcut and the file types of this copy (not another copy's); on both the invitation links' registration
// (0.105.0, item 244: on Linux quillbinder-join.desktop and its line in mimeapps.list stayed until then)
void removeSystemEntries()
{
#ifndef Q_OS_WIN
    {
        QString why;
        if (appmenu::hasEntry())
            appmenu::remove(&why);
    }
#else
    if (winshell::available()) {
        for (winshell::Item i : {winshell::Item::StartMenu, winshell::Item::Desktop, winshell::Item::FileTypes}) {
            QString why;
            if (winshell::state(i) == winshell::State::Here)
                winshell::remove(i, &why);
        }
    }
#endif
    QString why;
    if (joinlink::isRegistered() || QFileInfo::exists(joinlink::desktopFile()))
        joinlink::unregisterHandler(&why);
}

bool run(MainWindow *w, const uninstall::Plan &plan, bool exitAfter, QStringList *failed)
{
    // the project: closed as the writer closes it (saved; a hosted project is handed on, as when the last window closes)
    if (w && w->project() && !w->closeProject())
        return false;
    // Live Sync: off, and the service of this device ended (it would write into its folder again)
    {
        ui::programLiveSyncControl();
        livesync::LiveSyncControl &c = livesync::liveSyncControl();
        if (c.enabled())
            c.setEnabled(false);
        const QString name = collab::LocalLink::serverName(ui::liveSyncDir());
        QElapsedTimer t;
        t.start();
        while (collab::LocalServer::isServed(name, 200) && t.elapsed() < 6000) {
            QEventLoop l;
            QTimer::singleShot(200, &l, &QEventLoop::quit);
            l.exec();
        }
    }
    // the secrets in the system's key store (the wallet behind it is a file of the data folder, which goes with it)
    {
        // (the system's store itself: the PIN's wallet is a file of the data folder and goes with it, without asking for the PIN)
        crypto::KeyStore &ks = crypto::KeyStore::at(crypto::KeyStore::Place::System);
        for (const QString &e : secretplace::knownEntries()) {
            QString why;
            ks.remove(e, &why);
        }
    }
    removeSystemEntries();
    QStringList left;
    bool ok = uninstall::run(plan, &left);
#ifdef Q_OS_WIN
    // what the running program still holds (the program, its libraries) goes after it has ended
    if (!ok && !uninstall::programFolder(plan).isEmpty()) {
        QString why;
        if (uninstall::finishAfterExit(plan, &why)) {
            ok = true;
            left.clear();
        }
    }
#endif
    if (failed)
        *failed = left;
    if (ok && exitAfter) {
        std::fflush(nullptr);
        std::_Exit(0);   // (nothing may be written again: no settings, no profile, no session)
    }
    return ok;
}

} // namespace uninstallui

} // namespace qb
