#pragma once
// File > Options > Live Sync (0.99.0): the switch, this device's name, the hosting option, the paired devices, and two
// folded parts (More Ways to Connect, Details). Everything it shows comes from the program's LiveSyncControl; a change
// is carried out at once (switching on starts the service), so Pair a Device works without closing the window.
#include <QWidget>

#include <functional>

class QCheckBox;
class QTimer;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QTreeWidget;

namespace qb {
namespace livesync {

class LiveSyncPage : public QWidget
{
    Q_OBJECT
public:
    explicit LiveSyncPage(QWidget *parent = nullptr);
    void refresh();
    // 0.106.2 (item 280): the check of a sync server just chosen while sync over the internet is on: "" (none), "checking", "ok",
    // "refused" (0.115.0: it answers and does not let this device in), "no answer" (then the line says to try again later or to set up a server of one's own, with the way to the guide)
    QString serverCheck() const { return m_check; }
    static QString serverGuideUrl(); // the download page's part on the sync server (its guide is linked there)
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    QWidget *folded(const QString &title, const char *name, QWidget *body);
    void refreshDevices();
    void refreshWan();
    QCheckBox *m_on = nullptr;
    QLabel *m_reason = nullptr;
    QWidget *m_waitBox = nullptr; // 0.103.0 (item 212): Live Sync waits to be used
    QPushButton *m_start = nullptr;
    QLineEdit *m_name = nullptr;
    QCheckBox *m_keep = nullptr;
    QLabel *m_keys = nullptr;
    QTreeWidget *m_devices = nullptr;
    QPushButton *m_pair = nullptr;
    QPushButton *m_remove = nullptr;
    QLabel *m_addresses = nullptr;
    QPushButton *m_byAddress = nullptr;
    QLabel *m_details = nullptr;
    // 1.0 (card N3): Live Sync over the internet
    QCheckBox *m_wanOn = nullptr;
    QCheckBox *m_wanKeep = nullptr;
    QLineEdit *m_wanServer = nullptr;
    // 0.115.0: the login of a server that asks for one
    QLineEdit *m_wanUser = nullptr;
    QLineEdit *m_wanPassword = nullptr;
    QString m_loginNote;                              // what is missing or going on, shown in the state's line
    QString m_working, m_workingName, m_workingHost;  // the login whose key is being worked out
    void addressTyped();
    void takeCode(const QString &code);
    void loginTyped();
    QPushButton *m_wanCode = nullptr;
    QLabel *m_wanState = nullptr;
    QPushButton *m_wanHelp = nullptr;
    bool m_loading = false;
    std::function<void()> m_showCoopColor; // 0.106.2 (item 262): the Co-Op color button as the device stands now
    // 0.106.2 (item 280)
    void serverChosen();
    QLabel *m_wanGuide = nullptr;
    QTimer *m_checkTimer = nullptr;
    QString m_check;
};

} // namespace livesync
} // namespace qb
