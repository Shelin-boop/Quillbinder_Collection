#pragma once
// Pairing at the server: the window waits for a device, shows the six digits both sides have, and asks whether they are the same.
#include <QDialog>
#include <QTimer>

class QLabel;
class QPushButton;

namespace qbts {

class ServerCore;

class PairDialog : public QDialog
{
    Q_OBJECT
public:
    // where: the address and port the writer can type in at the device when it does not find the server
    PairDialog(ServerCore *core, const QString &where, QWidget *parent = nullptr);

    QLabel *codeLabel() const { return m_code; }
    QLabel *textLabel() const { return m_text; }
    QPushButton *matchButton() const { return m_match; }
    QPushButton *differButton() const { return m_differ; }
    bool isPaired() const { return m_paired; }

private:
    void begin();
    void showCode(const QString &code, const QString &device);
    void ended(bool ok, const QString &reason);
    void tick();
    void done(int result) override;

    ServerCore *m_core;
    QString m_where, m_device;
    QLabel *m_text = nullptr, *m_code = nullptr, *m_hint = nullptr;
    QPushButton *m_match = nullptr, *m_differ = nullptr, *m_again = nullptr, *m_close = nullptr;
    QTimer m_timer;
    bool m_waiting = false, m_paired = false;
};

} // namespace qbts
