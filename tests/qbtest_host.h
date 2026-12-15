// The test machine's programs for a suite on the emulated tablet (Android 0.106.0, item 340): the tablet has no Python, so the
// repository's Python tools that a suite runs on Linux (tools/make-package.py, release-notes.py, download-page.py ...) run on the
// machine that drives the tablet, through packaging/android/host-bridge.py: the request and its answer are files in
// /sdcard/Download/qbsuites/host; the bridge copies the tablet's paths among the arguments there and what the tool made back.
// hostRun() answers as a QProcess would (the merged output, the exit code), on Android only; ToolProcess is a QProcess for the
// suites' Python tools on every system: on the tablet through the bridge, elsewhere the process itself.
#pragma once

#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QThread>

namespace qbtest {

inline QString hostRun(const QString &program, const QStringList &args, int *rc = nullptr, int timeoutMs = 120000,
                       const QProcessEnvironment &env = QProcessEnvironment(), const QString &cwd = QString())
{
    static int n = 0;
    const QString dir = QStringLiteral("/sdcard/Download/qbsuites/host");
    QDir().mkpath(dir);
    const QString id = QStringLiteral("%1-%2").arg(QCoreApplication::applicationPid()).arg(++n);
    // the variables the suite set for the tool (those of its own environment stay the tablet's)
    QJsonObject vars;
    const QProcessEnvironment own = QProcessEnvironment::systemEnvironment();
    for (const QString &k : env.keys())
        if (own.value(k) != env.value(k))
            vars.insert(k, env.value(k));
    const QJsonObject req{{QStringLiteral("program"), program}, {QStringLiteral("args"), QJsonArray::fromStringList(args)},
                          {QStringLiteral("cwd"), cwd.isEmpty() ? QDir::currentPath() : cwd}, {QStringLiteral("env"), vars},
                          {QStringLiteral("timeout"), timeoutMs}};
    {
        QFile f(dir + QStringLiteral("/req-") + id + QStringLiteral(".part"));
        if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(req).toJson()) < 0) {
            if (rc)
                *rc = -1;
            return QStringLiteral("hostRun: the request cannot be written");
        }
    }
    QFile::rename(dir + QStringLiteral("/req-") + id + QStringLiteral(".part"), dir + QStringLiteral("/req-") + id + QStringLiteral(".json"));
    const QString res = dir + QStringLiteral("/res-") + id + QStringLiteral(".json");
    QElapsedTimer t;
    t.start();
    while (!QFile::exists(res) && t.elapsed() < timeoutMs + 120000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(150);
    }
    QFile f(res);
    if (!f.open(QIODevice::ReadOnly)) {
        if (rc)
            *rc = -1;
        return QStringLiteral("hostRun: no answer from the test machine (packaging/android/host-bridge.py) for %1").arg(program);
    }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    QFile::remove(res);
    if (rc)
        *rc = o.value(QStringLiteral("rc")).toInt(-1);
    return o.value(QStringLiteral("out")).toString();
}

// a QProcess-like call: python3 through the bridge on the tablet, the process itself elsewhere (the suites call it for python3 only)
// the test machine's tools a suite may run there: Python (the repository's tools) and openssl (the keys the release workflow makes with it)
inline bool isPython(const QString &program)
{
    const QString base = program.section(QLatin1Char('/'), -1);
    return base == QLatin1String("python3") || base == QLatin1String("python") || base == QLatin1String("openssl");
}

} // namespace qbtest
#endif

namespace qbtest {

class ToolProcess
{
public:
    void setProcessEnvironment(const QProcessEnvironment &e) { m_env = e; m_p.setProcessEnvironment(e); }
    void setWorkingDirectory(const QString &d) { m_cwd = d; m_p.setWorkingDirectory(d); }
    void setProcessChannelMode(QProcess::ProcessChannelMode m) { m_p.setProcessChannelMode(m); }
    void start(const QString &program, const QStringList &args)
    {
#ifdef Q_OS_ANDROID
        if (isPython(program)) {
            m_bridged = true;
            m_program = program;
            m_args = args;
            return;
        }
#endif
        m_p.start(program, args);
    }
    bool waitForStarted(int ms = 30000) { return m_bridged || m_p.waitForStarted(ms); }
    bool waitForFinished(int ms = 30000)
    {
#ifdef Q_OS_ANDROID
        if (m_bridged) {
            if (!m_done) {
                m_out = hostRun(m_program, m_args, &m_rc, ms < 0 ? 600000 : ms, m_env, m_cwd).toUtf8();
                m_done = true;
            }
            return m_rc != 124 && m_rc != -1;
        }
#endif
        return m_p.waitForFinished(ms);
    }
    int exitCode() const { return m_bridged ? m_rc : m_p.exitCode(); }
    QProcess::ExitStatus exitStatus() const { return m_bridged ? (m_rc >= 0 ? QProcess::NormalExit : QProcess::CrashExit) : m_p.exitStatus(); }
    QProcess::ProcessState state() const { return m_bridged ? QProcess::NotRunning : m_p.state(); }
    QByteArray readAll()
    {
        if (!m_bridged)
            return m_p.readAll();
        const QByteArray o = m_out;
        m_out.clear();
        return o;
    }
    QByteArray readAllStandardOutput() { return m_bridged ? readAll() : m_p.readAllStandardOutput(); }
    QByteArray readAllStandardError() { return m_bridged ? QByteArray() : m_p.readAllStandardError(); }
    QString errorString() const { return m_bridged ? QString() : m_p.errorString(); }
    void kill()
    {
        if (!m_bridged)
            m_p.kill();
    }

private:
    QProcess m_p;
    QProcessEnvironment m_env;
    QString m_cwd, m_program;
    QStringList m_args;
    QByteArray m_out;
    int m_rc = -1;
    bool m_bridged = false, m_done = false;
};

} // namespace qbtest
