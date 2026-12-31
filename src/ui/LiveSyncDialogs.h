#pragma once
// The dialogs of Live Sync (0.99.0, work package 7): pairing, joining a project, the hosted projects and the recovery
// drafts. All four are windows that do not block the program (non-modal): the other device's answer arrives while the
// writer goes on working. Each one is opened through the function at the end, which keeps one window of its kind.
#include "core/crypto/ProjectKeys.h"
#include "ui/LiveSyncControl.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QPointer>

#include <functional>

class QDialogButtonBox;
class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;
class QTreeWidget;
class QComboBox;
class QTimer;
class QLineEdit;
class QAction;

namespace qb {
namespace accessui {
class AskDialog;
class WaitDialog;
class WhoseBox;
} // namespace accessui
namespace livesync {

// What asks the writer for something small. The suites set these; the program leaves them empty (the real boxes).
struct DialogHooks {
    std::function<bool(QWidget *parent, const QString &title, const QString &text, const QString &action)> confirm;
    std::function<QString(QWidget *parent, const QString &title, const QString &label)> inputText;       // "" = canceled
    std::function<QString(QWidget *parent, const QString &title, const QString &label, const QStringList &items)> pickItem; // "" = canceled
    std::function<bool(QWidget *parent, collab::WanServer *server, QString *user)> syncServer; // 0.115.0 (false = canceled)
};
DialogHooks &dialogHooks();
bool confirmAction(QWidget *parent, const QString &title, const QString &text, const QString &action);
QString inputText(QWidget *parent, const QString &title, const QString &label);
QString pickItem(QWidget *parent, const QString &title, const QString &label, const QStringList &items);

// the backup state in one sentence ("Backup done. Last successful backup: ...")
QString backupText(const collab::BackupStatus &b);
// (0.111.0) "Last active device: ..." while no other device of the project is connected; "" else
QString lastActiveText(const collab::ProjectStatus &p);
// what "Not connected" means for the writer, with that
QString offlineText(const collab::ProjectStatus &p);
// Stop Sharing (host) or Leave (client): asks first, naming the devices online and the unconfirmed changes. True when done.
bool stopSharingFlow(QWidget *parent, const QString &uuid);
// 0.115.0: a copy of another device's project that cannot be opened here: asks, and leaves it. True: it is left, and the project can be joined once more
bool leaveCopyFlow(QWidget *parent, const LiveSyncControl::CannotOpen &copy);
// 0.114.0, before a project is shared or put on the server: the folder has the marks of a sharing that this device knows nothing of (its own one
// of before Live Sync was set up anew, or another device's). The writer is asked, and what the sharing left is put aside. True: go on.
bool earlierSharingFlow(QWidget *parent, const QString &folder);
// Transfer Hosting...: asks which online editor device gets it (desktops that may host); true when a transfer was started
bool transferHostingFlow(QWidget *parent, const QString &uuid);

// "123 456" from six digits
QString groupedCode(const QString &digits);

// Pairing, on both sides: the host opens its window, the other device picks it (or connects by address); both then show
// the other's name and the code in large digits and ask Codes Match / They Differ.
class PairingDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PairingDialog(QWidget *parent = nullptr);
    ~PairingDialog() override;
    // a code arrived (also when the other device started the pairing): show it
    void showCode(const QString &otherName, const QString &code);
    // 0.103.0 (item 213): opened to invite a device into this project: the device that is paired now gets in with this role
    void inviteInto(const QString &uuid, AccessEntry::Role role);

private:
    void refreshList();
    void refreshState();
    void finished(bool ok, const QString &text);
    void tick();
    void renewWindow();
    void refreshHint();
    void hideEvent(QHideEvent *e) override;
    QLabel *m_state = nullptr;
    QLabel *m_invite = nullptr; // (item 213) into which project
    bool m_inviting = false;
    QString m_inviteTitle;
    QLabel *m_hint = nullptr;   // what to do when nothing is found (item 179)
    QElapsedTimer m_shown;
    bool m_findable = false;    // this device is to be found while the window is open
    bool m_answered = false;    // paired: the result stays to be read
    int m_renewals = 0;
    QListWidget *m_list = nullptr;
    QPushButton *m_openWindow = nullptr;
    QPushButton *m_pair = nullptr;
    QPushButton *m_address = nullptr;
    QLabel *m_other = nullptr;
    QLabel *m_code = nullptr;
    QPushButton *m_match = nullptr;
    QPushButton *m_differ = nullptr;
    QWidget *m_codeBox = nullptr;
    QTimer *m_timer = nullptr;
    bool m_codeShown = false;
};

// Join a Project: the paired hosts' shared projects; unpaired hosts only as "Pair first". 1.0 (card N4): and below them "Join
// with a Code": a join code or link pasted (or opened, or read by the tablet's camera), for a host over the internet. 0.103.0 (item 214):
// a paired device that can be reached and gave this one no access yet can be asked ("Ask to Join"). 0.115.0: this device's copies that cannot be
// opened stand in the list, too, and can be left there.
class JoinDialog : public QDialog
{
    Q_OBJECT
public:
    explicit JoinDialog(QWidget *parent = nullptr);
    // a code or link to join with (a link that was opened): the field shows it; nothing starts before the writer's Join
    void setCode(const QString &codeOrLink);
    void choose(const QString &uuid); // the project's row, when it has one
signals:
    // the copy is whole: open this folder (the window that opened the dialog does)
    void openProject(const QString &folder);

private:
    void refresh();
    void chosen();          // the choice in the list changed
    QString aboutCopy() const;
    void ask(const QString &deviceId, const QString &name);
    void endAsk();          // the question is over
    void hideEvent(QHideEvent *e) override;
    QTreeWidget *m_tree = nullptr;
    QPushButton *m_join = nullptr;
    QPushButton *m_askCancel = nullptr;
    bool m_asking = false;
    QPushButton *m_pairFirst = nullptr;
    QLineEdit *m_code = nullptr;
    QPushButton *m_codeJoin = nullptr;
    QPushButton *m_scan = nullptr;
    QLabel *m_codeNote = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_note = nullptr;
    QList<LiveSyncControl::CannotOpen> m_broken; // 0.115.0: those of the list
    bool m_aboutCopy = false; // the note is about the chosen one of them
    QString m_joinError;     // LIVESYNC-9: why the last join failed; kept until a new join starts or the choice changes
    bool m_rebuilding = false; // the tree is being rebuilt: that is no choice of the writer
    QString m_listSignature; // what the list showed last: the timer rebuilds the tree only when it changed
};

// Hosted Projects: participants, access per device (Editor, Reader, None), priority, backup state, Stop Sharing,
// Transfer Hosting.
class HostedProjectsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit HostedProjectsDialog(QWidget *parent = nullptr);
    void selectProject(const QString &uuid);

private:
    void refreshProjects();
    void refreshAccess();
    QString currentUuid() const;
    QComboBox *m_projects = nullptr;
    QTreeWidget *m_devices = nullptr;
    QPushButton *m_invite = nullptr; // 0.103.0 (item 213)
    QAction *m_inviteWan = nullptr;
    QLabel *m_backup = nullptr;
    QPushButton *m_up = nullptr;
    QPushButton *m_down = nullptr;
    QPushButton *m_stop = nullptr;
    QPushButton *m_transfer = nullptr;
};

// Recovery Drafts: changes kept on this device; never deleted by themselves.
class DraftsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit DraftsDialog(QWidget *parent = nullptr);
    // only the drafts of this project ("" = all)
    void setProject(const QString &uuid);

private:
    void refresh();
    void updateButtons();
    QString currentId() const;
    QString m_uuid;
    QTreeWidget *m_tree = nullptr;
    QPushButton *m_compare = nullptr;
    QPushButton *m_keep = nullptr;
    QPushButton *m_take = nullptr;
    QPushButton *m_delete = nullptr;
    QLabel *m_empty = nullptr;
    QLabel *m_note = nullptr; // what the last action did, or why it could not
};

// 1.0 (card N4): Invite over the Internet: the host's invitation for one project: the join code, the link and the QR code,
// good for 10 minutes and for one device; when a device comes with it, the window asks whether to let it in (as an editor or
// a reader). Closing the window ends the invitation (a code not used yet is good no more).
class InviteDialog : public QDialog
{
    Q_OBJECT
public:
    // `makeCode` false: the window only answers a question (a device came with a code after the window was closed)
    explicit InviteDialog(const QString &uuid, bool makeCode, QWidget *parent = nullptr);
    ~InviteDialog() override;
    QString uuid() const { return m_uuid; }
    collab::JoinCode code() const { return m_codeNow; }
    // a device asks to join: the question with its name
    void askJoin(const QString &deviceName, const QString &title);
    // a new code (the old one is good no more)
    void newCode();

private:
    void refreshTime();
    void answer(bool allow, AccessEntry::Role role);
    QString m_uuid;
    collab::JoinCode m_codeNow;
    qint64 m_madeAt = 0;
    QLabel *m_intro = nullptr;
    QLabel *m_qr = nullptr;
    QLineEdit *m_codeField = nullptr;
    QLineEdit *m_linkField = nullptr;
    QLabel *m_time = nullptr;
    QWidget *m_askBox = nullptr;
    QLabel *m_ask = nullptr;
    QLabel *m_result = nullptr;
    QPushButton *m_new = nullptr;
    QTimer *m_tick = nullptr;
};

// 0.103.0 (item 214): the host: a paired device asks to join a project: which one, and as an editor or a reader, or not. Closing the
// window says no. It asks nobody but its two functions, so that the program and the service process can show it.
// (0.113.0: a project with a key of its own: the writer says whose device it is, and the yes gives access as well)
struct AccessAskKeys {
    std::function<crypto::projectkeys::Right(const QString &uuid)> rightHere; // this device's right to the project's keys (None: it has no keys of its own)
    std::function<void(const QString &uuid, crypto::projectkeys::Right right)> expect; // called before the answer
    bool mine = false;                                                                 // the device is one of the writer's own already
    static AccessAskKeys of(collab::KeyAccess *access, const QString &deviceId);       // (null: none)
};
class AccessAskDialog : public QDialog
{
    Q_OBJECT
public:
    using Offers = QList<QPair<QString, QString>>; // uuid, title
    using Answer = std::function<void(const QString &uuid, AccessEntry::Role role)>;
    AccessAskDialog(const QString &deviceName, const QString &uuid, const Offers &offers, Answer answer, QWidget *parent = nullptr, AccessAskKeys keys = AccessAskKeys());
    // the question is over (answered, or the other device gave up): closes without an answer
    void over();

private:
    void done(int r) override;
    void give(AccessEntry::Role role);
    void follow(); // the project that is chosen has a key of its own, or not
    QComboBox *m_project = nullptr;
    QPushButton *m_allow = nullptr, *m_reader = nullptr;
    accessui::WhoseBox *m_whose = nullptr;
    Answer m_answer;
    AccessAskKeys m_keys;
};

// 0.112.0: a Quillbinder server asks this device to open the locks of its encrypted projects. Closing the window says no. Like the one
// above it asks nobody but its functions.
class VaultAskDialog : public QDialog
{
    Q_OBJECT
public:
    using Answer = std::function<void(bool allow)>;
    using Unlock = std::function<bool(QWidget *parent, const QString &fingerprint)>; // asks for the passphrase of the key
    VaultAskDialog(const LiveSyncControl::VaultQuestion &question, Answer answer, Unlock unlock, QWidget *parent = nullptr);
    void over(); // answered on another device, or taken back: closes without an answer
    static bool askPassphrase(QWidget *parent, const QString &fingerprint); // the Unlock of the program

private:
    void done(int r) override;
    Answer m_answer;
};

// open (or raise) the window of its kind; each is shown without blocking
PairingDialog *showPairingDialog(QWidget *parent);
JoinDialog *showJoinDialog(QWidget *parent);
HostedProjectsDialog *showHostedProjectsDialog(QWidget *parent, const QString &uuid = QString());
DraftsDialog *showDraftsDialog(QWidget *parent, const QString &uuid = QString());
// (item 213) the pairing window, for a device that gets into this project when it is paired
PairingDialog *showNetworkInvite(QWidget *parent, const QString &uuid, AccessEntry::Role role);
// (item 214) the question of a paired device (one window for each device)
AccessAskDialog *showAccessAsk(QWidget *parent, const QString &deviceId, const QString &deviceName, const QString &uuid);
// 0.113.0: the question of a device that wants to open an encrypted project (one window for each), and the window of a device that waits for the answer
accessui::AskDialog *showAccessQuestion(QWidget *parent, const QString &uuid, const QString &deviceId);
accessui::WaitDialog *showAccessWait(QWidget *parent, const QString &uuid);
void accessWaitOver(const QString &uuid, const QString &folder); // the copy is whole: the Join window opens it if it is there, else the window that waited offers it
// (0.112.0) the question of a server about its locks (one window for each question)
VaultAskDialog *showVaultAsk(QWidget *parent, const LiveSyncControl::VaultQuestion &question);
bool isVaultAskOpen(const LiveSyncControl::VaultQuestion &question); // (Android 0.112.0)
// (card N4) the invitation window of a project (one at a time; another project's closes first)
InviteDialog *showInviteDialog(QWidget *parent, const QString &uuid, bool makeCode = true);

// ---- 1.0 (card N3): Live Sync over the internet
// the state at the sync server in one sentence (`code`: 0 = online, else a QBWAN_RELAY_* code of tools/QbWan.h)
QString wanRelaySentence(int code, const QString &server);
// 0.106.2 (item 280): a sync server just chosen does not answer: try again later, or set up a server of one's own
QString serverSilentText(const QString &server);
// the help window's text when no direct connection could be made: what this device knows (only what iroh reports: the
// server's state, its own addresses, whether one is a public IPv4 or IPv6 address) and the steps for the rest. HTML.
QString wanHelpText(const WanInfo &info, const QString &device);

// 0.115.0: a project's own sync server: its address or its server code, and the login of one that asks for it. False when canceled;
// `user` is the login's name ("" without one, or when a server code holds the login)
bool askSyncServer(QWidget *parent, collab::WanServer *server, QString *user);
class SyncServerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SyncServerDialog(QWidget *parent = nullptr);
    collab::WanServer server() const { return m_result; }
    QString user() const { return m_name; }
    void accept() override; // checks what was typed and works out the login's key; closes when all is there

private:
    void say(const QString &note);
    QLineEdit *m_address = nullptr;
    QLineEdit *m_user = nullptr;
    QLineEdit *m_password = nullptr;
    QLabel *m_note = nullptr;
    QDialogButtonBox *m_box = nullptr;
    collab::WanServer m_result;
    QString m_name;
};
// "No Direct Connection": the help window (one; it does not block); `device` names the device no direct path was found to
// ("" when the writer opens it from the options)
class WanHelpDialog : public QDialog
{
    Q_OBJECT
public:
    explicit WanHelpDialog(QWidget *parent = nullptr);
    void setDevice(const QString &device);
    void refresh();

private:
    QLabel *m_text = nullptr;
    QString m_device;
};
WanHelpDialog *showWanHelp(QWidget *parent, const QString &device = QString());

} // namespace livesync
} // namespace qb
