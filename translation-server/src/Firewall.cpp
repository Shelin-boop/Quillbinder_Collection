#include "Firewall.h"

#include <QFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QTimer>

namespace qbts {

// Runs a program of the system without the AppImage's library path (the system's tools take the system's libraries), 20 s at most;
// a window that asks for the password may take as long as the writer needs.
void Firewall::run(const QString &program, const QStringList &arguments, std::function<void(int, const QString &)> done)
{
    if (m_run)
        return m_run(program, arguments, std::move(done));
    auto *p = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove(QStringLiteral("LD_LIBRARY_PATH"));
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    p->setProcessEnvironment(env);
    p->setProcessChannelMode(QProcess::MergedChannels);
    connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            p->deleteLater();
            done(-1, QString());
        }
    });
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus st) {
        p->deleteLater();
        done(st == QProcess::NormalExit ? code : -2, QString::fromLocal8Bit(p->readAll()).trimmed());
    });
    if (program != QLatin1String("pkexec"))
        QTimer::singleShot(20000, p, [p] { p->kill(); });
    p->start(program, arguments);
}

void Firewall::set(State state, const QString &name)
{
    m_state = state;
    m_name = name;
    emit changed();
}

void Firewall::refresh(quint16 port)
{
    run(QStringLiteral("firewall-cmd"), {QStringLiteral("--state")}, [this, port](int code, const QString &out) {
        if (code != 0 || !out.contains(QLatin1String("running")) || out.contains(QLatin1String("not running")))
            return askUfw(port);
        // (a zone may have a whole range of ports open, as Fedora's workstations do: firewalld looks into the ranges itself)
        run(QStringLiteral("firewall-cmd"), {QStringLiteral("--query-port=%1/tcp").arg(port)}, [this](int c, const QString &o) {
            const QString word = o.section(QLatin1Char('\n'), -1).trimmed();
            set(c == 0 && word == QLatin1String("yes") ? State::Open : word == QLatin1String("no") ? State::Closed : State::Unknown,
                QStringLiteral("firewalld"));
        });
    });
}

// ufw tells its rules to the administrator only; whether it is on, and the rules it keeps, may be read by everybody on most systems
void Firewall::askUfw(quint16 port)
{
    QFile conf(QStringLiteral("/etc/ufw/ufw.conf"));
    if (!conf.open(QIODevice::ReadOnly)
        || !QRegularExpression(QStringLiteral("^ENABLED=yes"), QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption)
                .match(QString::fromUtf8(conf.readAll())).hasMatch())
        return set(State::None, QString());
    QFile rules(QStringLiteral("/etc/ufw/user.rules"));
    if (!rules.open(QIODevice::ReadOnly))
        return set(State::Unknown, QStringLiteral("ufw"));
    set(QString::fromUtf8(rules.readAll()).contains(QStringLiteral("--dport %1 -j ACCEPT").arg(port)) ? State::Open : State::Closed,
        QStringLiteral("ufw"));
}

QStringList Firewall::commands(const QString &firewall, quint16 port)
{
    if (firewall == QLatin1String("firewalld"))
        return {QStringLiteral("firewall-cmd --permanent --add-port=%1/tcp --add-service=mdns").arg(port), QStringLiteral("firewall-cmd --reload")};
    if (firewall == QLatin1String("ufw"))
        return {QStringLiteral("ufw allow %1/tcp").arg(port), QStringLiteral("ufw allow 5353/udp")};
    return {};
}

void Firewall::open(quint16 port)
{
    const QStringList commands = Firewall::commands(m_name, port);
    if (commands.isEmpty())
        return emit opened(false, QString());
    // (one question for the password, not one for each command; nothing in the line comes from outside this program)
    run(QStringLiteral("pkexec"), {QStringLiteral("sh"), QStringLiteral("-c"), commands.join(QStringLiteral(" && "))},
        [this, port](int code, const QString &out) {
            emit opened(code == 0, code == 126 || code == 127 ? QString() : out);
            refresh(port);
        });
}

} // namespace qbts
