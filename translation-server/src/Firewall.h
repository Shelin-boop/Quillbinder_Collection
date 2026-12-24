#pragma once
// The computer's firewall, as far as it concerns the server: does it let the devices in, and the command that opens the server's port.
// The system asks for the administrator's password itself; the server never sees it.
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

namespace qbts {

class Firewall : public QObject
{
    Q_OBJECT
public:
    enum class State {
        Unknown,    // no answer yet, or none that can be read
        None,       // no firewall that this class knows is active
        Open,       // the port is open
        Closed,     // the port is not open
    };
    Q_ENUM(State)
    explicit Firewall(QObject *parent = nullptr) : QObject(parent) {}

    // asks the system anew (the answer comes with changed())
    void refresh(quint16 port);
    // opens the port for good: opened(ok, the system's words when it failed)
    void open(quint16 port);

    State state() const { return m_state; }
    QString name() const { return m_name; }          // "firewalld", "ufw"; empty: none
    // the same commands for the terminal, for whoever wants to see or do it alone
    static QStringList commands(const QString &firewall, quint16 port);

    // the checks: another answer than the system's. run(program, arguments, done(exit code, output))
    using Run = std::function<void(const QString &, const QStringList &, std::function<void(int, const QString &)>)>;
    void setRunForTest(Run run) { m_run = std::move(run); }

signals:
    void changed();
    void opened(bool ok, const QString &detail);

private:
    void run(const QString &program, const QStringList &arguments, std::function<void(int, const QString &)> done);
    void set(State state, const QString &name);
    void askUfw(quint16 port);

    Run m_run;
    State m_state = State::Unknown;
    QString m_name;
};

} // namespace qbts
