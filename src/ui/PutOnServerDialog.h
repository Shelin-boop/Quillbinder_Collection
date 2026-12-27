#pragma once
// "Put on the Server..." of the Live Sync menu (0.111.0): says what it means, lets the writer choose the server when there are several,
// and shows how far it is. The work goes on without the window, so it can be closed at any time.
#include "ui/LiveSyncControl.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;

namespace qb {
namespace livesync {

class PutOnServerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PutOnServerDialog(QWidget *parent = nullptr);
    void setProject(const QString &folder, const QString &title);

private:
    void refresh();
    void begin();
    void showStep(int step);
    QString serverId() const;
    QString m_folder, m_title;
    QString m_result;     // how it ended; stays until it is begun again
    bool m_done = false;
    QLabel *m_intro, *m_who, *m_serverLabel, *m_state;
    QComboBox *m_server;
    QProgressBar *m_progress;
    QPushButton *m_put, *m_close;
};

// one window of its kind, above `parent`
PutOnServerDialog *showPutOnServerDialog(QWidget *parent, const QString &folder, const QString &title);

} // namespace livesync
} // namespace qb
