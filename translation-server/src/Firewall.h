#pragma once
// The computer's firewall, as far as it concerns the server: does it let the devices in, and the rule that lets them in. Windows itself
// asks for the permission to change it; the server runs without the administrator's rights and never gets them.
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class QThread;

namespace qbts {

class Firewall : public QObject
{
    Q_OBJECT
public:
    enum class State {
        Unknown,    // no answer yet, or none that can be read
        None,       // Windows Firewall is off (another product may be there instead)
        Open,       // the port is open
        Closed,     // the port is not open
    };
    Q_ENUM(State)

    // What Windows Firewall says, as far as the answer needs it (Windows' own interface INetFwPolicy2; nothing in the language of the
    // system is read)
    struct Rule {
        bool enabled = true, inbound = true, allow = true;
        QString program;        // "": every program
        int protocol = 256;     // 6 TCP, 17 UDP, 256 any
        QString ports;          // "50574", "5000-6000,50574", "*"
        int profiles = 0;       // of the kinds of network it is for (1 domain, 2 private, 4 public), as bits
        bool limited = false;   // for a service or an app of the store only
    };
    struct Report {
        bool read = false;      // false: Windows gave no answer
        struct Profile {        // a kind of network that this computer is in now
            int bit = 0;
            bool on = true, blocksAll = false, allowsUnasked = false;
        };
        QList<Profile> profiles;
        QList<Rule> rules;
    };
    static State judge(const Report &report, const QString &program, quint16 port);

    explicit Firewall(QObject *parent = nullptr) : QObject(parent) {}
    ~Firewall() override;

    // asks the system anew (the answer comes with changed())
    void refresh(quint16 port);
    // opens the port for good: opened(ok, why not; empty when the person said no to Windows' question)
    void open(quint16 port);
    // takes every rule for this program out again (the uninstaller); waits for the answer
    bool closeAndWait();
    bool openAndWait(quint16 port);

    State state() const { return m_state; }
    QString name() const { return m_name; }          // "Windows Firewall"; empty: none
    // the command that opens the port for this program, and the one that takes its rules out: for cmd.exe with the administrator's rights
    static QString openCommand(const QString &program, quint16 port);
    static QString closeCommand(const QString &program);

    // the checks: other answers than the system's. The command's end: 0 is done, -1 is a no to Windows' question.
    void setSystemForTest(std::function<Report()> look, std::function<int(const QString &)> run)
    {
        m_look = std::move(look);
        m_run = std::move(run);
    }

signals:
    void changed();
    void opened(bool ok, const QString &detail);

private:
    void set(State state);

    std::function<Report()> m_look;
    std::function<int(const QString &)> m_run;
    QPointer<QThread> m_looking, m_opening;
    int m_again = 0;            // the port to ask for once the present question is answered
    State m_state = State::Unknown;
    QString m_name;
};

} // namespace qbts
