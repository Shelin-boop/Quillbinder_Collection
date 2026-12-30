#include "ui/ProjectAccess.h"

#include "core/Project.h"
#include "core/collab/KeyAccess.h"
#include "core/TestSwitches.h"
#include "ui/HintLabel.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/MainWindow.h"
#include "ui/ProjectCryptoUi.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace qb {
namespace accessui {

namespace pk = crypto::projectkeys;

QString rightText(pk::Right right)
{
    switch (right) {
    case pk::Right::Own: return Dialog::tr("one of your own");
    case pk::Right::LetsIn: return Dialog::tr("somebody else's, may let in others");
    case pk::Right::Reader: return Dialog::tr("somebody else's");
    case pk::Right::Server: return Dialog::tr("server");
    case pk::Right::None: break;
    }
    return Dialog::tr("none");
}

Dialog::Dialog(const QString &title, const QString &folder, Actions actions, QWidget *parent) : QDialog(parent), m_folder(folder), m_do(std::move(actions))
{
    setObjectName(QStringLiteral("projectAccess"));
    setWindowTitle(tr("Devices of \u201c%1\u201d").arg(title));
    auto *v = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("These devices open the project. To let in one more, choose Join a Project... there, in the menu of its Live Sync button: the question then "
                                "comes up here."),
                             this);
    intro->setWordWrap(true);
    v->addWidget(intro);
    m_list = new QTreeWidget(this);
    m_list->setObjectName(QStringLiteral("accessList"));
    m_list->setRootIsDecorated(false);
    m_list->setHeaderLabels({tr("Device"), tr("Whose"), tr("Let in"), tr("By")});
    m_list->setMinimumHeight(150);
    v->addWidget(m_list, 1);
    m_letsIn = new QCheckBox(tr("May let in others"), this);
    m_letsIn->setObjectName(QStringLiteral("accessLetsIn"));
    m_remove = new QPushButton(tr("Remove..."), this);
    m_remove->setObjectName(QStringLiteral("accessRemove"));
    m_remove->setAutoDefault(false);
    auto *row = new QHBoxLayout;
    row->addWidget(m_letsIn);
    row->addStretch(1);
    row->addWidget(m_remove);
    v->addLayout(row);
    m_waiting = new QWidget(this);
    auto *asks = new QHBoxLayout(m_waiting);
    asks->setContentsMargins(0, 0, 0, 0);
    m_waitingText = new QLabel(m_waiting);
    m_waitingText->setObjectName(QStringLiteral("accessWaiting"));
    m_waitingText->setTextFormat(Qt::PlainText);
    m_waitingText->setWordWrap(true);
    auto *answer = new QPushButton(tr("Answer..."), m_waiting);
    answer->setObjectName(QStringLiteral("accessAnswer"));
    answer->setAutoDefault(false);
    asks->addWidget(m_waitingText, 1);
    asks->addWidget(answer);
    v->addWidget(m_waiting);
    connect(answer, &QPushButton::clicked, this, [this] {
        const auto go = m_do.answer;
        accept();
        if (go)
            go();
    });
    m_note = new QLabel(this);
    m_note->setObjectName(QStringLiteral("accessNote"));
    m_note->setWordWrap(true);
    hintlabel::style(m_note);
    v->addWidget(m_note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    v->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, [this] { follow(); });
    connect(m_letsIn, &QCheckBox::toggled, this, [this](bool on) { changeRight(on); });
    connect(m_remove, &QPushButton::clicked, this, [this] { removeSelected(); });
    refresh();
    resize(640, 380);
}

const pk::Device *Dialog::selected() const
{
    const QTreeWidgetItem *it = m_list->selectedItems().value(0);
    return it ? m_info.find(it->data(0, Qt::UserRole).toString()) : nullptr;
}

void Dialog::refresh(const QString &problem)
{
    const pk::Device *s = selected();
    const QString had = s ? s->card.fingerprint : QString();
    m_info = pk::read(m_folder);
    m_list->clear();
    for (const pk::Device &d : std::as_const(m_info.devices)) {
        const QDateTime made = QDateTime::fromString(d.made, Qt::ISODate).toLocalTime();
        const QString name = d.card.name.isEmpty() ? tr("(no name)") : d.card.name;
        auto *it = new QTreeWidgetItem(m_list, {d.here ? tr("%1 (this device)").arg(name) : name, rightText(d.right),
                                                made.isValid() ? made.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QString(),
                                                d.by.isEmpty() ? tr("the recovery sheet") : d.by == d.card.name ? QString() : d.by});
        it->setData(0, Qt::UserRole, d.card.fingerprint);
        if (d.here) {
            QFont f = it->font(0);
            f.setBold(true);
            it->setFont(0, f);
        }
        if (d.card.fingerprint == had)
            it->setSelected(true);
    }
    for (int c = 0; c < 4; ++c)
        m_list->resizeColumnToContents(c);
    m_note->setText(!m_info.ok                          ? m_info.why
                    : m_info.here != pk::Right::Own ? tr("Only a device of the project's owner can change this list.")
                                                    : tr("Removing a device gives the project a new key, and its files are encrypted once more. What the device has read or copied before stays "
                                                         "with it. The recovery sheet stays valid."));
    if (!problem.isEmpty())
        m_note->setText(problem);
    const QStringList names = m_do.waiting ? m_do.waiting() : QStringList();
    m_waiting->setVisible(!names.isEmpty());
    m_waitingText->setText(tr("Waiting to be let in: %1").arg(names.join(QStringLiteral(", "))));
    follow();
}

void Dialog::follow()
{
    m_following = true;
    const pk::Device *d = selected();
    const bool mine = m_info.here == pk::Right::Own;
    const bool other = d && (d->right == pk::Right::Reader || d->right == pk::Right::LetsIn);
    m_letsIn->setEnabled(mine && other);
    m_letsIn->setChecked(d && (d->right == pk::Right::LetsIn || d->right == pk::Right::Own));
    m_letsIn->setToolTip(d && d->right == pk::Right::Own ? tr("Your own devices always may.") : QString());
    m_remove->setEnabled(mine && d && !d->here);
    m_remove->setToolTip(d && d->here ? tr("A device cannot take the access away from itself. Do it on another of your devices.") : QString());
    m_following = false;
}

void Dialog::changeRight(bool mayLetIn)
{
    const pk::Device *d = selected();
    if (m_following || !d || !m_do.setRight)
        return;
    const QString why = m_do.setRight(d->card.fingerprint, mayLetIn ? pk::Right::LetsIn : pk::Right::Reader);
    refresh();
    if (!why.isEmpty())
        m_note->setText(why);
}

void Dialog::removeSelected()
{
    const pk::Device *s = selected();
    if (!s || !m_do.remove)
        return;
    const pk::Device d = *s;
    const QString title = tr("Remove a Device"), text = tr("Take the access to this project away from \u201c%1\u201d?\n\nThe project gets a new key, and its files are encrypted once more. Your other "
                                                           "devices get the new key by themselves. What \u201c%1\u201d has read or copied before stays with it.")
                                                            .arg(d.card.name);
    if (m_do.sure) {
        if (!m_do.sure(title, text))
            return;
    } else {
        QMessageBox box(QMessageBox::Question, title, text, QMessageBox::NoButton, this);
        box.setObjectName(QStringLiteral("accessRemoveAsk"));
        QPushButton *go = box.addButton(tr("Remove"), QMessageBox::AcceptRole);
        box.setDefaultButton(box.addButton(QMessageBox::Cancel));
        box.exec();
        if (box.clickedButton() != go)
            return;
    }
    accept();
    m_do.remove(d);
}

namespace {
// the project of the window as Live Sync knows it: its keys are changed there (null: it is not shared)
collab::KeyAccess *sharedKeys(MainWindow *window, QString *uuid)
{
    const Project *p = window ? window->project() : nullptr;
    if (!p || !window->liveSyncShared(p->indexPath()))
        return nullptr;
    livesync::LiveSyncControl &c = livesync::liveSyncControl();
    *uuid = c.model() ? c.model()->projectOfFolder(p->folderPath()).uuid : QString();
    return uuid->isEmpty() ? nullptr : c.keys();
}
} // namespace

bool takeAway(MainWindow *window, const QStringList &fingerprints, QString *error)
{
    Project *p = window ? window->project() : nullptr;
    if (!p)
        return false;
    QString uuid;
    if (window->liveSyncShared(p->indexPath())) {
        collab::KeyAccess *k = sharedKeys(window, &uuid);
        if (!k && error)
            *error = ui::notConnected();
        return k && k->takeAway(uuid, fingerprints, error);
    }
    const pk::Changed c = pk::takeAway(p->folderPath(), fingerprints, error);
    return c.ok && ui::changeProjectKeys(window, c, error);
}

void run(MainWindow *window)
{
    Project *p = window ? window->project() : nullptr;
    if (!p || crypto::settingsOf(p->folderPath()).keySet.isEmpty())
        return;
    const QString folder = p->folderPath();
    const QPointer<MainWindow> win(window);
    const bool shared = window->liveSyncShared(p->indexPath());
    QString uuid;
    const QPointer<collab::KeyAccess> keys(shared ? sharedKeys(window, &uuid) : nullptr);
    Dialog::Actions a;
    a.setRight = [folder, shared, keys, uuid](const QString &fingerprint, pk::Right right) {
        QString why;
        if (shared) {
            if (!keys)
                return ui::notConnected();
            return keys->setRight(uuid, fingerprint, right, &why) ? QString() : why;
        }
        const pk::Files f = pk::setRight(folder, fingerprint, right, &why);
        if (!f.isEmpty() && pk::writeFiles(folder, f, &why))
            return QString();
        return why.isEmpty() ? Dialog::tr("This could not be changed.") : why;
    };
    a.remove = [win, keys, uuid](const pk::Device &d) {
        // (once the dialog is gone: the project is closed for it, if Live Sync does not share it)
        QTimer::singleShot(0, win, [win, keys, uuid, d] {
            QString why;
            const auto say = [win](const QString &text) {
                if (win && !text.isEmpty() && !QB_TEST_ENV_SET("QB_NO_DIALOGS"))
                    QMessageBox::warning(win, Dialog::tr("Remove a Device"), text);
            };
            if (win && keys) { // (the host's answer comes later)
                auto *once = new QObject(win);
                QTimer::singleShot(60000, once, &QObject::deleteLater);
                QObject::connect(keys, &collab::KeyAccess::changed, once, [once, uuid, say](const QString &u, bool ok, const QString &problem) {
                    if (u != uuid)
                        return;
                    once->deleteLater();
                    if (!ok)
                        say(problem);
                });
            }
            if (win && !takeAway(win, {d.card.fingerprint}, &why))
                say(why);
        });
    };
    if (keys) {
        a.waiting = [keys, uuid] {
            QStringList names;
            if (keys)
                for (const collab::KeyAccess::Ask &x : keys->asks())
                    if (x.uuid == uuid)
                        names << x.name;
            return names;
        };
        a.answer = [win, keys, uuid] {
            QTimer::singleShot(0, win, [win, keys, uuid] {
                if (win && keys)
                    for (const collab::KeyAccess::Ask &x : keys->asks())
                        if (x.uuid == uuid)
                            livesync::showAccessQuestion(win, uuid, x.device);
            });
        };
    }
    Dialog dlg(p->title(), folder, a, window);
    if (keys) {
        QObject::connect(keys, &collab::KeyAccess::changed, &dlg, [&dlg, uuid](const QString &u, bool ok, const QString &why) {
            if (u == uuid)
                dlg.refresh(ok ? QString() : why);
        });
        QObject::connect(keys, &collab::KeyAccess::decided, &dlg, [&dlg] { dlg.refresh(); });
        QObject::connect(keys, &collab::KeyAccess::asksChanged, &dlg, [&dlg] { dlg.refresh(); });
    }
    dlg.exec();
}

} // namespace accessui
} // namespace qb
