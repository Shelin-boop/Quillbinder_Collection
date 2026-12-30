#include "ui/AddonDialogs.h"
#include "ui/Ask.h"
#include "AppInfo.h"
#include "core/ItemIcons.h"
#include "core/Launcher.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include "core/TestSwitches.h"
#include <QTextBrowser>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <unistd.h>
#include <QJniEnvironment>
#include <QJniObject>
#include <QTimer>
#include <QtCore/qcoreapplication_platform.h>

namespace qb {

using namespace addons;

static QString kindLabel(const Manifest &m)
{
    if (m.kind == QLatin1String("core"))
        return QObject::tr("Program update");
    if (m.kind == QLatin1String("bundle"))
        return QObject::tr("Update bundle");
    return QObject::tr("Add-on");
}

static QString describeOne(const PackageInfo &info, bool heading)
{
    const Manifest &m = info.manifest;
    QString h;
    if (heading)
        h += QStringLiteral("<p><b>%1 %2</b> &nbsp;<span style='color:gray'>%3</span></p>")
                 .arg(m.name.toHtmlEscaped(), m.version.toHtmlEscaped(), kindLabel(m));
    if (!m.description.isEmpty())
        h += QStringLiteral("<p>%1</p>").arg(m.description.toHtmlEscaped());
    if (!info.provides.isEmpty() && m.kind != QLatin1String("bundle"))
        h += QStringLiteral("<p>%1 %2</p>").arg(QObject::tr("Contains:"), info.provides.join(QLatin1String(", ")).toHtmlEscaped());
    if (!m.whatsNew.isEmpty()) {
        h += QStringLiteral("<p>%1</p><ul>").arg(QObject::tr("What's new:"));
        for (const QString &w : m.whatsNew)
            h += QStringLiteral("<li>%1</li>").arg(w.toHtmlEscaped());
        h += QLatin1String("</ul>");
    }
    if (!info.note.isEmpty())
        h += QStringLiteral("<p><i>%1</i></p>").arg(info.note.toHtmlEscaped());
    return h;
}

QString describePackage(const PackageInfo &info)
{
    QString h = describeOne(info, false);
    for (const PackageInfo &n : info.nested)
        h += QLatin1String("<hr>") + describeOne(n, true);
    return h;
}

// 0.94.0: the technical lines of the add-ons in the package (their manifests' "details"), for the collapsed part of the window
QString describeDetails(const PackageInfo &info)
{
    QString h;
    auto one = [&h](const PackageInfo &pi, bool heading) {
        if (pi.manifest.details.isEmpty())
            return;
        if (heading)
            h += QStringLiteral("<p><b>%1</b></p>").arg(pi.manifest.name.toHtmlEscaped());
        h += QLatin1String("<ul>");
        for (const QString &d : pi.manifest.details)
            h += QStringLiteral("<li>%1</li>").arg(d.toHtmlEscaped());
        h += QLatin1String("</ul>");
    };
    one(info, !info.nested.isEmpty());
    for (const PackageInfo &n : info.nested)
        one(n, true);
    return h;
}

bool relaunchApplication()
{
    // Android (0.91.3, 2026-11-16): the app's own start screen again, in a new task; the process then ends, and
    // Android starts a new one for that screen (an app cannot start a second program of its own there)
    QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return false;
    QJniEnvironment env;
    const QJniObject pm = context.callObjectMethod("getPackageManager", "()Landroid/content/pm/PackageManager;");
    const QJniObject name = context.callObjectMethod("getPackageName", "()Ljava/lang/String;");
    QJniObject intent = pm.callObjectMethod("getLaunchIntentForPackage", "(Ljava/lang/String;)Landroid/content/Intent;",
                                            name.object<jstring>());
    if (env.checkAndClearExceptions() || !intent.isValid())
        return false;
    intent.callObjectMethod("addFlags", "(I)Landroid/content/Intent;", jint(0x10000000 | 0x00008000)); // NEW_TASK, CLEAR_TASK
    env->CallVoidMethod(context.object(), env.findMethod(env.findClass("android/content/Context"), "startActivity",
                                                         "(Landroid/content/Intent;)V"),
                        intent.object());
    if (env.checkAndClearExceptions())
        return false;
    QTimer::singleShot(400, [] {
        QJniObject::callStaticMethod<void>("java/lang/System", "exit", "(I)V", jint(0));
    });
    return true;
    // Through the AppImage when there is one: its loader picks the active
    // program version. A plain build simply starts itself again.
    QString program = qEnvironmentVariable("APPIMAGE");
    if (program.isEmpty())
        program = QCoreApplication::applicationFilePath();
    QList<QByteArray> args = {QFile::encodeName(program)};
    for (const QString &a : QCoreApplication::arguments().mid(1))
        if (!a.endsWith(QLatin1String(".qbpkg"), Qt::CaseInsensitive) && a != QLatin1String("--install"))
            args << a.toLocal8Bit();
    QList<char *> argv;
    for (QByteArray &a : args)
        argv << a.data();
    argv << nullptr;

    // Started by hand rather than with QProcess: the new process must not
    // inherit our open files. One of them keeps the old AppImage mounted.
    const long maxFd = ::sysconf(_SC_OPEN_MAX);
    const pid_t pid = ::fork();
    if (pid == 0) {
        ::setsid();
        for (int fd = 3; fd < maxFd; ++fd)
            ::close(fd);
        ::execv(argv.first(), argv.data());
        ::_exit(127);
    }
    return pid > 0;
}

bool runInstallPackage(QWidget *parent, const QString &file, bool *restart)
{
    if (restart)
        *restart = false;
    const PackageInfo info = inspect(file);
    if (!info.isValid()) {
        QMessageBox::warning(parent, QObject::tr("Install"),
                             QObject::tr("\"%1\" cannot be installed.\n\n%2").arg(QFileInfo(file).fileName(), info.error));
        return false;
    }
    // 0.65.0 (audit F12): a program update without the project's signature is not offered at all
    const QString refused = trustProblem(info, Unsigned::AllowAddons);
    if (!refused.isEmpty()) {
        QMessageBox::warning(parent, QObject::tr("Install"),
                             QObject::tr("\"%1\" cannot be installed.\n\n%2").arg(QFileInfo(file).fileName(), refused));
        return false;
    }
    // 0.114.0: a version of the program is one complete file since 0.107.0; the small updates before it do not start any more
    bool update = info.manifest.kind == QLatin1String("core");
    for (const PackageInfo &n : info.nested)
        update = update || n.manifest.kind == QLatin1String("core");
    if (update) {
        QMessageBox::warning(parent, QObject::tr("Install"),
                             QObject::tr("\"%1\" is an update of the program of the old kind, which is no longer used. Every version is one "
                                         "complete file now: Help > Add-ons and Updates > Check for Updates shows the newest one.")
                                 .arg(QFileInfo(file).fileName()));
        return false;
    }
    QDialog dlg(parent);
    dlg.setWindowTitle(QObject::tr("Install %1").arg(kindLabel(info.manifest)));
    dlg.resize(560, 460);
    auto *lay = new QVBoxLayout(&dlg);
    auto *head = new QLabel(QStringLiteral("<h3>%1 %2</h3><span style='color:gray'>%3 &middot; %4</span>")
                                .arg(info.manifest.name.toHtmlEscaped(), info.manifest.version.toHtmlEscaped(),
                                     kindLabel(info.manifest), QFileInfo(file).fileName().toHtmlEscaped()),
                            &dlg);
    head->setWordWrap(true);
    lay->addWidget(head);
    auto *text = new QTextBrowser(&dlg);
    text->setHtml(describePackage(info));
    lay->addWidget(text, 1);
    // the technical lines (libraries, runtime) stay under "Details", collapsed (0.94.0)
    const QString detailsHtml = describeDetails(info);
    if (!detailsHtml.isEmpty()) {
        auto *toggle = new QToolButton(&dlg);
        toggle->setObjectName(QStringLiteral("addonDetailsToggle"));
        toggle->setText(QObject::tr("Details"));
        toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        toggle->setArrowType(Qt::RightArrow);
        toggle->setCheckable(true);
        toggle->setAutoRaise(true);
        lay->addWidget(toggle);
        auto *details = new QTextBrowser(&dlg);
        details->setObjectName(QStringLiteral("addonDetails"));
        details->setHtml(detailsHtml);
        details->setMaximumHeight(150);
        details->hide();
        lay->addWidget(details);
        QObject::connect(toggle, &QToolButton::toggled, details, [toggle, details](bool on) {
            details->setVisible(on);
            toggle->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
        });
    }
    bool hasCode = false;
    // 0.64.1 (audit X-3): also versioned libraries ("libavcodec.so.60"), everything under plugins/
    // (command plugins start programs during compile), templates (archives unpacked into new projects),
    // and every program update
    auto scan = [&](const PackageInfo &pi) {
        if (pi.manifest.kind == QLatin1String("core"))
            hasCode = true;
        for (const FileEntry &fe : pi.manifest.files) {
            const QString path = fe.path.toLower();
            const QString name = path.section(QLatin1Char('/'), -1);
            hasCode = hasCode || fe.executable || path.startsWith(QLatin1String("plugins/")) || path.contains(QLatin1String("/plugins/"))
                      || path.startsWith(QLatin1String("templates/")) || name.endsWith(QLatin1String(".so"))
                      || name.contains(QLatin1String(".so.")) || name.endsWith(QLatin1String(".dll")) || name.endsWith(QLatin1String(".exe"))
                      || name.endsWith(QLatin1String(".dylib"));
        }
    };
    scan(info);
    for (const PackageInfo &n : info.nested)
        scan(n);
    const bool signedOk = info.trusted();
    if (signedOk) {
        // 0.91.3: an add-on signed with an add-on key names that key; the project vouches for it with the release key
        auto *note = new QLabel(info.signer.isEmpty()
                                    ? QObject::tr("Signed by the Quillbinder project: it is the package the project published, "
                                                  "unchanged.")
                                    : QObject::tr("Signed with the add-on key \"%1\", which the Quillbinder project vouches for: "
                                                  "it is the add-on as published, unchanged.")
                                          .arg(info.signer),
                                &dlg);
        note->setObjectName(QStringLiteral("addonSignedNote"));
        note->setWordWrap(true);
        lay->addWidget(note);
    } else {
        // 0.65.0 (audit F12): add-ons without the project's signature come with a warning, and Cancel is the default
        auto *unsignedNote = new QLabel(QObject::tr("Not signed by the Quillbinder project: it can come from anyone. Install "
                                                    "it only if you made it yourself or trust where it comes from."),
                                        &dlg);
        unsignedNote->setObjectName(QStringLiteral("addonUnsignedWarning"));
        unsignedNote->setWordWrap(true);
        QFont bold = unsignedNote->font();
        bold.setBold(true);
        unsignedNote->setFont(bold);
        lay->addWidget(unsignedNote);
        if (hasCode) {
            auto *warn = new QLabel(QObject::tr("It contains program code (libraries, plugins that can start programs, or "
                                                "templates), which runs with your rights."),
                                    &dlg);
            warn->setObjectName(QStringLiteral("addonCodeWarning"));
            warn->setWordWrap(true);
            lay->addWidget(warn);
        }
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dlg);
    QPushButton *ok = buttons->addButton(QObject::tr("Install"), QDialogButtonBox::AcceptRole);
    ok->setDefault(signedOk);
    if (!signedOk)
        buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    lay->addWidget(buttons);
    if (dlg.exec() != QDialog::Accepted)
        return false;

    QStringList log;
    QString err;
    bool needRestart = false;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool done = install(file, &log, &err, &needRestart);
    QApplication::restoreOverrideCursor();
    if (!done) {
        QMessageBox::warning(parent, QObject::tr("Install"), QObject::tr("The installation failed.\n\n%1").arg(err));
        return false;
    }
    if (needRestart) {
        QMessageBox box(QMessageBox::Information, QObject::tr("Install"), log.join(QLatin1Char('\n')), QMessageBox::NoButton, parent);
        box.setInformativeText(QObject::tr("Restart %1 to finish.").arg(QLatin1String(QB_APP_NAME)));
        QPushButton *now = box.addButton(QObject::tr("Restart Now"), QMessageBox::AcceptRole);
        box.addButton(QObject::tr("Later"), QMessageBox::RejectRole);
        box.exec();
        if (restart)
            *restart = box.clickedButton() == now;
    } else {
        QMessageBox::information(parent, QObject::tr("Install"), log.join(QLatin1Char('\n')));
    }
    return true;
}

// ------------------------------------------------------------------ manager

AddonManagerDialog::AddonManagerDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Add-on Manager"));
    resize(720, 600);
    auto *lay = new QVBoxLayout(this);

    lay->addWidget(new QLabel(tr("<b>Parts of the Program</b>"), this));
    auto *hint = new QLabel(tr("Untick a part to switch it off. Nothing has to be downloaded or installed here: the parts come with the program."), this);
    hint->setWordWrap(true);
    lay->addWidget(hint);
    m_parts = new QTreeWidget(this);
    m_parts->setObjectName(QStringLiteral("addonParts"));
    m_parts->setHeaderLabels({tr("Part"), tr("Version"), tr("Contains")});
    m_parts->setRootIsDecorated(false);
    m_parts->header()->setStretchLastSection(true);
    lay->addWidget(m_parts, 4);
    m_othersBox = new QWidget(this);
    m_othersBox->setObjectName(QStringLiteral("addonOthers"));
    auto *ol = new QVBoxLayout(m_othersBox);
    ol->setContentsMargins(0, 8, 0, 0);
    ol->addWidget(new QLabel(tr("<b>Add-ons by Others</b>"), m_othersBox));
    m_addons = new QTreeWidget(m_othersBox);
    m_addons->setObjectName(QStringLiteral("addonList"));
    m_addons->setHeaderLabels({tr("Add-on"), tr("Version"), tr("Contains")});
    m_addons->setRootIsDecorated(false);
    m_addons->header()->setStretchLastSection(true);
    ol->addWidget(m_addons, 1);
    auto *orow = new QHBoxLayout;
    m_removeAddon = new QPushButton(tr("Remove Add-on"), m_othersBox);
    m_removeAddon->setObjectName(QStringLiteral("addonRemove"));
    orow->addWidget(m_removeAddon);
    orow->addStretch(1);
    ol->addLayout(orow);
    lay->addWidget(m_othersBox, 2);
    m_details = new QTextBrowser(this);
    m_details->setMaximumHeight(110);
    lay->addWidget(m_details, 1);
    m_restartHint = new QLabel(this);
    m_restartHint->setObjectName(QStringLiteral("addonRestartHint"));
    m_restartHint->hide();
    lay->addWidget(m_restartHint);

    auto *row = new QHBoxLayout;
    auto *installBtn = new QPushButton(icons::action(QStringLiteral("document-import")), tr("Install From File…"), this);
    installBtn->setObjectName(QStringLiteral("addonInstallFile"));
    installBtn->setToolTip(tr("Installs an add-on that somebody else made (a file ending in .qbpkg)."));
    // 0.100.0 (audit BUILTIN-4): looks at the files of every part of the program again and installs those that are damaged or missing
    auto *repair = new QPushButton(tr("Repair Parts"), this);
    repair->setObjectName(QStringLiteral("repairParts"));
    repair->setToolTip(tr("Installs the parts of the program again that are missing or damaged, from the program's own files."));
    repair->setEnabled(canRepairParts());
    auto *close = new QPushButton(tr("Close"), this);
    close->setDefault(true);
    row->addWidget(installBtn);
    row->addWidget(repair);
    row->addStretch(1);
    row->addWidget(close);
    lay->addLayout(row);

    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    connect(installBtn, &QPushButton::clicked, this, &AddonManagerDialog::installFromFile);
    connect(repair, &QPushButton::clicked, this, [this] {
        QStringList log;
        QString err;
        QApplication::setOverrideCursor(Qt::WaitCursor); // (the engine for the AI models takes some seconds)
        const bool ok = repairParts(&log, &err);
        QApplication::restoreOverrideCursor();
        if (!QB_TEST_ENV_SET("QB_NO_DIALOGS")) {
            if (ok)
                QMessageBox::information(this, windowTitle(), tr("The parts of the program are in order. A part that was installed again is used after a restart."));
            else
                QMessageBox::warning(this, windowTitle(), err);
        }
        refresh();
        emit contentChanged();
    });
    connect(m_addons, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (!m_updating && m_addons->currentItem())
            m_parts->clearSelection();
        updateButtons();
    });
    connect(m_parts, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (!m_updating && m_parts->currentItem())
            m_addons->clearSelection();
        updateButtons();
    });
    const auto changed = [this](QTreeWidgetItem *it, int col) {
        if (m_updating || col != 0)
            return;
        // 0.92.0 (QBA-F05): a choice that could not be written is told (before: back to the old state after the
        // restart, without a word)
        QString why;
        if (!addons::setEnabled(it->data(0, Qt::UserRole).toString(), it->checkState(0) == Qt::Checked, &why))
            QMessageBox::warning(this, tr("Add-on Manager"),
                                 tr("The change could not be saved, so it will be undone when the program starts again.\n\n%1").arg(why));
        if (it->data(0, Qt::UserRole + 1).toBool()) { // has plugins: needs a restart
            m_restart = true;
            m_restartHint->setText(tr("Changes take effect after a restart."));
            m_restartHint->show();
        }
        emit contentChanged();
    };
    connect(m_addons, &QTreeWidget::itemChanged, this, changed);
    connect(m_parts, &QTreeWidget::itemChanged, this, changed);
    connect(m_removeAddon, &QPushButton::clicked, this, [this] {
        QTreeWidgetItem *it = selectedAddon();
        if (!it)
            return;
        if (ask::question(this, windowTitle(), tr("Remove the add-on \"%1\"?").arg(it->text(0)), QMessageBox::Yes | QMessageBox::No, QMessageBox::No, tr("Remove")) != QMessageBox::Yes)
            return;
        QString err;
        if (!removeAddon(it->data(0, Qt::UserRole).toString(), &err))
            QMessageBox::warning(this, windowTitle(), err);
        refresh();
        emit contentChanged();
    });
    refresh();
}

void AddonManagerDialog::refresh()
{
    m_updating = true;
    m_addons->clear();
    m_parts->clear();
    for (const Installed &in : installedAddons()) {
        const bool part = in.builtIn;
        auto *it = new QTreeWidgetItem(part ? m_parts : m_addons);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(0, in.enabled ? Qt::Checked : Qt::Unchecked);
        it->setText(0, in.manifest.name);
        it->setText(1, in.manifest.version);
        it->setText(2, in.replaced       ? tr("A part of the program now: this add-on is no longer loaded, and the program takes over its notes (it can be removed)")
                       : in.otherRuntime ? tr("Built for an older program: install its new version (its code is not loaded)")
                                         : in.provides.join(QLatin1String(", ")));
        it->setData(0, Qt::UserRole, in.manifest.id);
        it->setData(0, Qt::UserRole + 3, in.builtIn); // a part of the program: cannot be removed
        bool plugins = false;
        for (const FileEntry &fe : in.manifest.files)
            plugins = plugins || fe.path.startsWith(QLatin1String("plugins/")) || fe.path.startsWith(QLatin1String("dictionaries/"));
        it->setData(0, Qt::UserRole + 1, plugins);
        QString d = in.manifest.description.toHtmlEscaped();
        if (!in.manifest.author.isEmpty())
            d += QStringLiteral("<br><span style='color:gray'>%1</span>").arg(in.manifest.author.toHtmlEscaped());
        it->setData(0, Qt::UserRole + 2, d);
    }
    m_parts->resizeColumnToContents(0);
    m_addons->resizeColumnToContents(0);
    m_othersBox->setVisible(m_addons->topLevelItemCount() > 0);
    m_details->clear();
    m_updating = false;
    updateButtons();
}

QTreeWidgetItem *AddonManagerDialog::selectedAddon() const
{
    if (m_addons->currentItem() && m_addons->currentItem()->isSelected())
        return m_addons->currentItem();
    if (m_parts->currentItem() && m_parts->currentItem()->isSelected())
        return m_parts->currentItem();
    return m_addons->currentItem() ? m_addons->currentItem() : m_parts->currentItem();
}

void AddonManagerDialog::updateButtons()
{
    QTreeWidgetItem *a = selectedAddon();
    m_removeAddon->setEnabled(a != nullptr && a->treeWidget() == m_addons && !a->data(0, Qt::UserRole + 3).toBool());
    if (a)
        m_details->setHtml(a->data(0, Qt::UserRole + 2).toString());
}

void AddonManagerDialog::installFromFile()
{
    const QString f = QFileDialog::getOpenFileName(this, tr("Install From File"), QDir::homePath(),
                                                   tr("%1 packages (*.qbpkg)").arg(QLatin1String(QB_APP_NAME)));
    if (f.isEmpty())
        return;
    bool restart = false;
    if (runInstallPackage(this, f, &restart)) {
        refresh();
        emit contentChanged();
        if (restart) {
            m_restart = true;
            done(2); // caller restarts
        }
    }
}

} // namespace qb
