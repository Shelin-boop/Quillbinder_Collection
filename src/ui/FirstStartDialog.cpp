// The questions of the first start (0.62); see FirstStartDialog.h.
#include "ui/FirstStartDialog.h"
#include "core/TestSwitches.h"
#include "AppInfo.h"
#include "core/Backup.h"
#include "core/SettingsLayer.h"
#include "core/UpdateCheck.h"
#include "ui/AppMenuEntry.h"
#include "ui/AppSettings.h"
#include "ui/HintLabel.h"
#include "ui/Language.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScreen>
#include <QRadioButton>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

namespace qb {

FirstStartDialog::FirstStartDialog(QWidget *parent, bool again) : QDialog(parent)
{
    setObjectName(QStringLiteral("firstStartDialog"));
    // 0.81.0 (audit of 0.80.0, S-07): Qt adds the program's name to every window title itself
    setWindowTitle(again ? tr("This Computer") : tr("First Start"));
    const AppSettings &s = AppSettings::instance();
    auto *outer = new QVBoxLayout(this);
    auto *body = new QWidget(this);
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(body);
    // 0.81.0 (audit of 0.80.0, S-09): only the backups; which settings come first (a project's own or the program's)
    // is no question for someone who has no project yet: it keeps its standard (a project's own settings first) and
    // stays in File > Options > General > Startup
    auto *intro = new QLabel(tr("Before you start: how your projects are backed up. Everything is filled in already: OK "
                                "keeps it as it is. You can change all of it later in File > Options."),
                             body);
    intro->setObjectName(QStringLiteral("firstStartIntro"));
    intro->setWordWrap(true);
    v->addWidget(intro);

    // 0.95.0 (item 102): the language, taken from the system when it is one the program speaks
    {
        auto *lang = new QGroupBox(tr("Language"), body);
        auto *lf = new QFormLayout(lang);
        m_language = new QComboBox(lang);
        m_language->setObjectName(QStringLiteral("firstLanguage"));
        for (const QString &code : language::available())
            m_language->addItem(language::displayName(code), code);
        m_language->setCurrentIndex(qMax(0, m_language->findData(s.language)));
        lf->addRow(tr("Language of the program:"), m_language);
        auto *langHint = new QLabel(tr("A language you choose here is used from the next start of the program."), lang);
        langHint->setObjectName(QStringLiteral("firstLanguageHint"));
        langHint->setWordWrap(true);
        hintlabel::style(langHint);
        lf->addRow(langHint);
        v->addWidget(lang);
    }


    auto *backups = new QGroupBox(tr("Backups"), body);
    auto *bf = new QFormLayout(backups);
    m_backup = new QCheckBox(tr("Make a backup of a project automatically when it is closed"), backups);
    m_backup->setObjectName(QStringLiteral("firstBackup"));
    m_backup->setChecked(s.backupOnClose);
    bf->addRow(m_backup);
    m_keep = new QSpinBox(backups);
    m_keep->setObjectName(QStringLiteral("firstBackupKeep"));
    m_keep->setRange(1, 100);
    m_keep->setValue(s.backupKeep);
    // 0.95.0: the field holds only the number; the words stand before and after it
    auto *keepRow = new QWidget(backups);
    keepRow->setObjectName(QStringLiteral("firstBackupKeepRow"));
    auto *kl = new QHBoxLayout(keepRow);
    kl->setContentsMargins(0, 0, 0, 0);
    auto *keepBefore = new QLabel(tr("Keep the newest"), keepRow);
    keepBefore->setBuddy(m_keep);
    keepBefore->setObjectName(QStringLiteral("firstBackupKeepBefore"));
    auto *keepAfter = new QLabel(tr("backups of each project"), keepRow);
    keepAfter->setObjectName(QStringLiteral("firstBackupKeepAfter"));
    kl->addWidget(keepBefore);
    kl->addWidget(m_keep);
    kl->addWidget(keepAfter);
    kl->addStretch(1);
    m_keep->setToolTip(backup::keptText()); // 0.111.0: what stays, as File > Options > Backup says it
    keepRow->setToolTip(backup::keptText());
    bf->addRow(keepRow);
    auto *row = new QHBoxLayout;
    m_folder = new QLineEdit(s.backupDir.isEmpty() ? backup::defaultDirectory() : QDir::toNativeSeparators(s.backupDir),
                             backups);
    m_folder->setObjectName(QStringLiteral("firstBackupFolder"));
    auto *choose = new QPushButton(tr("Choose…"), backups);
    row->addWidget(m_folder, 1);
    row->addWidget(choose);
    bf->addRow(tr("Folder:"), row);
    // 0.70.0 (audit A U-05): a backup on the same drive is lost with it
    auto *driveHint = new QLabel(tr("Best on another drive (a USB stick, a second disk, a folder your sync program "
                                    "copies), so that the backups outlive a failing disk. File > Back Up > Restore From "
                                    "Backup brings one back."),
                                 backups);
    driveHint->setObjectName(QStringLiteral("firstBackupHint"));
    hintlabel::style(driveHint);
    bf->addRow(driveHint);
    connect(choose, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Folder for Backups"), m_folder->text());
        if (!d.isEmpty())
            m_folder->setText(QDir::toNativeSeparators(d));
    });
    auto enable = [this](bool on) {
        m_keep->setEnabled(on);
        m_folder->setEnabled(on);
    };
    connect(m_backup, &QCheckBox::toggled, this, enable);
    enable(m_backup->isChecked());
    v->addWidget(backups);

    // 0.94.0: the application menu (the AppImage on Linux) and the check for updates, on this page too, so that the
    // first start has one window and one OK
    if (!again && appmenu::runsFromAppImage()) {
        auto *menu = new QGroupBox(tr("Application Menu"), body);
        auto *mv = new QVBoxLayout(menu);
        m_menuAdd = new QCheckBox(tr("Add %1 to the application menu, so that you can start it like any other program and "
                                     "open projects by double-clicking them")
                                      .arg(QLatin1String(QB_APP_NAME)),
                                  menu);
        m_menuAdd->setObjectName(QStringLiteral("firstMenuAdd"));
        m_menuAdd->setChecked(true);
        mv->addWidget(m_menuAdd);
        if (appmenu::canMove()) {
            m_menuMove = new QCheckBox(tr("Move the AppImage to %1, a fixed place the menu entry starts it from")
                                           .arg(QDir::toNativeSeparators(appmenu::applicationsFolder())),
                                       menu);
            m_menuMove->setObjectName(QStringLiteral("firstMenuMove"));
            m_menuMove->setChecked(true);
            mv->addWidget(m_menuMove);
            connect(m_menuAdd, &QCheckBox::toggled, m_menuMove, &QWidget::setEnabled);
        }
        auto *later = new QLabel(tr("Help > Add to Application Menu or Remove From Application Menu changes this later. If you move the AppImage "
                                "yourself, add it to the menu again."), menu);
        later->setObjectName(QStringLiteral("firstMenuHint"));
        later->setWordWrap(true);
        hintlabel::style(later);
        mv->addWidget(later);
        v->addWidget(menu);
    }
    if (!again && !qEnvironmentVariableIsSet("QB_NO_UPDATE_CHECK") && !updates::State::load().noteShown) {
        auto *upd = new QGroupBox(tr("Check for Updates"), body);
        auto *uv = new QVBoxLayout(upd);
        m_updates = new QCheckBox(tr("Look for updates when the program starts"), upd);
        m_updates->setObjectName(QStringLiteral("firstUpdates"));
        m_updates->setChecked(true);
        uv->addWidget(m_updates);
        // 0.109.0 (the audit of 2026-12-18, item 390): as the manual says, the server sees the computer's internet address
        auto *note = new QLabel(tr("%1 fetches one small file, at most once a day, and tells you when a newer version of the "
                                   "program or of an installed add-on is there. Nothing about you is sent; as with every "
                                   "connection, the server (GitHub) sees your computer's internet address. You can switch this "
                                   "off or on at any time with Help > Add-ons and Updates > Check for Updates at Startup.")
                                    .arg(QLatin1String(QB_APP_NAME)),
                                upd);
        note->setObjectName(QStringLiteral("firstUpdatesNote"));
        note->setWordWrap(true);
        hintlabel::style(note);
        uv->addWidget(note);
        v->addWidget(upd);
    }


    // 0.109.0 (item 390): the window as high as its wrapped lines need at its width, any room left below them (before, the
    // height was measured for a narrower window, and the extra room showed as an empty band above the first line)
    v->addStretch(1);
    auto *bb = new QDialogButtonBox(again ? QDialogButtonBox::Ok | QDialogButtonBox::Cancel : QDialogButtonBox::Ok, this);
    outer->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    const int width = 620;
    outer->activate();
    resize(width, outer->hasHeightForWidth() ? outer->totalHeightForWidth(width) : sizeHint().height());
}

void FirstStartDialog::take()
{
    AppSettings &s = AppSettings::instance();
    if (m_language && language::available().contains(m_language->currentData().toString()))
        s.language = m_language->currentData().toString();
    s.backupOnClose = m_backup->isChecked();
    s.backupKeep = m_keep->value();
    const QString folder = QDir::fromNativeSeparators(m_folder->text().trimmed());
    s.backupDir = folder.isEmpty() ? backup::defaultDirectory() : folder;
    QDir().mkpath(s.backupDir);
    s.save();
    markDone();
}

bool FirstStartDialog::addToMenu() const { return m_menuAdd && m_menuAdd->isChecked(); }

bool FirstStartDialog::moveAppImage() const { return addToMenu() && m_menuMove && m_menuMove->isChecked(); }

bool FirstStartDialog::checkForUpdates() const { return m_updates && m_updates->isChecked(); }

bool FirstStartDialog::due()
{
    if (QB_TEST_ENV_SET("QB_NO_DIALOGS") || QB_TEST_ENV_SET("QB_SKIP_FIRST_START"))
        return false;
    QSettings p(settingslayer::programFile(), QSettings::IniFormat);
    return !p.value(QStringLiteral("app/firstStartDone")).toBool();
}

void FirstStartDialog::markDone()
{
    QSettings p(settingslayer::programFile(), QSettings::IniFormat);
    p.setValue(QStringLiteral("app/firstStartDone"), true);
    p.sync();
}

} // namespace qb
