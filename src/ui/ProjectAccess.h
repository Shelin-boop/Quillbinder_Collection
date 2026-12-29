#pragma once
// The devices that open an encrypted project with a key of its own (0.113.0, core/crypto/ProjectKeys.h): who has access, who let it in, whether it
// may let in others, and taking the access away. File > Options > Encryption, Devices...
#include "core/crypto/ProjectKeys.h"

#include <QDialog>

#include <functional>

class QCheckBox;
class QLabel;
class QPushButton;
class QTreeWidget;

namespace qb {
class MainWindow;
namespace accessui {

// what a right is called in the program
QString rightText(crypto::projectkeys::Right right);

// The list. It changes nothing itself: `setRight` and `remove` do it, and return "" or why not. (The window's project: run().)
class Dialog : public QDialog
{
    Q_OBJECT
public:
    struct Actions {
        std::function<QString(const QString &fingerprint, crypto::projectkeys::Right right)> setRight;
        std::function<void(const crypto::projectkeys::Device &device)> remove; // the dialog is closed when it is called
        std::function<bool(const QString &title, const QString &text)> sure;   // (a suite answers by itself)
        std::function<QStringList()> waiting;                                  // the names of the devices that ask for access now (Live Sync)
        std::function<void()> answer;                                          // shows their questions; the dialog is closed when it is called
    };
    Dialog(const QString &title, const QString &projectFolder, Actions actions, QWidget *parent = nullptr);
    void refresh(const QString &problem = QString());

private:
    void follow();
    void changeRight(bool mayLetIn);
    void removeSelected();
    const crypto::projectkeys::Device *selected() const;

    QString m_folder;
    Actions m_do;
    crypto::projectkeys::Info m_info;
    QTreeWidget *m_list = nullptr;
    QCheckBox *m_letsIn = nullptr;
    QPushButton *m_remove = nullptr;
    QLabel *m_note = nullptr, *m_waitingText = nullptr;
    QWidget *m_waiting = nullptr;
    bool m_following = false;
};

// the list of the window's project
void run(MainWindow *window);
// takes the access of these devices away: the window's project gets a new key. False with *error.
bool takeAway(MainWindow *window, const QStringList &fingerprints, QString *error);

} // namespace accessui
} // namespace qb
