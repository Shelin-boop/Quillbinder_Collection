#pragma once
// The question at the server: a device that is not known wants to use it. A window of its own, because the server's window is mostly
// closed; it goes by itself when the device takes its question back or nobody answers.
#include <QDialog>
#include <QTimer>

class QLabel;
class QPushButton;

namespace qbts {

class ServerCore;

class AllowDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AllowDialog(ServerCore *core, QWidget *parent = nullptr);

    QLabel *textLabel() const { return m_text; }
    QPushButton *allowButton() const { return m_allow; }
    QPushButton *refuseButton() const { return m_refuse; }
    static constexpr int kPauseMs = 700;   // a click or a key that was meant for another window answers nothing

private:
    void ask(const QString &name, const QString &address);
    void done(int result) override;

    ServerCore *m_core;
    QLabel *m_text = nullptr;
    QPushButton *m_allow = nullptr, *m_refuse = nullptr;
    QTimer m_pause;
    bool m_open = false;   // the question waits for its answer
};

} // namespace qbts
