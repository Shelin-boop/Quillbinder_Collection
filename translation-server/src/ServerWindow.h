#pragma once
// The server's one window. Its first part is the setup, three steps that say whether they are done: the translation model, the
// firewall, the devices. The line above shows what the server is doing; the same picture is the symbol in the taskbar.
#include "Status.h"

#include <QPointer>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QProgressBar;
class QPushButton;
class QSettings;
class QSpinBox;
class QThread;

namespace tp {
class ModelStore;
}

namespace qbts {

class EngineWorker;
class Firewall;
class ServerCore;

class ServerWindow : public QWidget
{
    Q_OBJECT
public:
    ServerWindow(ServerCore *core, EngineWorker *worker, tp::ModelStore *store, Firewall *firewall, QSettings *settings,
                 QWidget *parent = nullptr);
    ~ServerWindow() override;

    Status status() const { return m_status; }
    QString statusLine() const;                      // "On. Ready for your devices."
    QSystemTrayIcon *tray() const { return m_tray; }
    void turn(bool on);                              // also kept for the next start
    void present();                                  // in front of the other windows
    void quit();                                     // ends the program
    // "192.168.1.20", or several; empty: no network
    static QStringList addresses();

    static QString defaultName();                    // the computer's name
    static constexpr quint16 kLowestPort = 1024;

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    QWidget *buildHeader();
    QGroupBox *buildModel();
    QGroupBox *buildFirewall();
    QGroupBox *buildDevices();
    QGroupBox *buildSettings();
    void buildTray();
    void refresh();                                  // everything that can change by itself
    void refreshModel();
    void refreshDevices();
    void refreshFirewall();
    void refreshHeader();
    void chooseModel(const QString &id);
    void useModel();                                 // the chosen one, when it is there, goes to the worker
    void takeFile();
    void pairDevice();
    void openFirewall();
    QString where() const;                           // "192.168.1.20:50574"

    ServerCore *m_core;
    EngineWorker *m_worker;
    tp::ModelStore *m_store;
    Firewall *m_firewall;
    QSettings *m_settings;
    Status m_status = Status::Off;
    int m_step = 0;
    bool m_quitting = false;
    QTimer m_blink, m_minute;
    QString m_error;                                 // why it could not be turned on
    QString m_modelMessage;
    qint64 m_holdUntil = 0;                          // short work stays visible for a moment
    QString m_lastDevice;

    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_menu = nullptr;
    QAction *m_menuState = nullptr, *m_menuOn = nullptr;

    QLabel *m_picture = nullptr, *m_title = nullptr, *m_line = nullptr;
    QPushButton *m_onButton = nullptr;
    QGroupBox *m_modelBox = nullptr, *m_firewallBox = nullptr, *m_devicesBox = nullptr;
    QComboBox *m_model = nullptr, *m_device = nullptr;
    QLabel *m_modelText = nullptr, *m_firewallText = nullptr, *m_devicesText = nullptr;
    QProgressBar *m_progress = nullptr;
    QPushButton *m_download = nullptr, *m_file = nullptr, *m_open = nullptr, *m_pair = nullptr, *m_remove = nullptr;
    QListWidget *m_devices = nullptr;
    QLineEdit *m_name = nullptr;
    QSpinBox *m_port = nullptr, *m_rest = nullptr;
    QCheckBox *m_autostart = nullptr;
    QPointer<QThread> m_copying;
};

} // namespace qbts
