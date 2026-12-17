#pragma once
// Times of the steps of a save, written to the error output when the program runs with
// QB_TIMING=1 (0.60.5). Costs nothing otherwise. 0.100.0 (STF4): also the start of a transcription, the AI engine's
// load and device list, a model's load and the calls of the model registry (on which thread each ran).
//
//   timing::Laps laps;
//   ... laps.lap("texts"); ... laps.lap("project file");
//   laps.print("save");   // "timing: save 41 ms: texts 3, project file 12, ..."

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QStringList>
#include <QThread>
#include <cstdio>

namespace qb {
namespace timing {

inline bool enabled()
{
    static const bool on = qEnvironmentVariableIsSet("QB_TIMING");
    return on;
}

// 0.100.0 (STF4): where a step ran; the window thread must never be the one that waits long
inline const char *threadName()
{
    const QCoreApplication *app = QCoreApplication::instance();
    return app && QThread::currentThread() == app->thread() ? "window thread" : "work thread";
}

// one line "timing: <text>" (the text starts with "<what> <n> ms", as the lines of Laps do)
inline void print(const QString &text)
{
    if (enabled())
        std::fprintf(stderr, "timing: %s\n", qPrintable(text));
}

class Laps
{
public:
    Laps()
    {
        if (enabled()) {
            m_all.start();
            m_step.start();
        }
    }
    void lap(const char *step)
    {
        if (enabled())
            m_parts << QStringLiteral("%1 %2").arg(QLatin1String(step)).arg(m_step.restart());
    }
    void print(const char *what) const
    {
        if (enabled())
            std::fprintf(stderr, "timing: %s %lld ms: %s\n", what, static_cast<long long>(m_all.elapsed()),
                         qPrintable(m_parts.join(QStringLiteral(", "))));
    }
    void print(const QString &what) const { print(qPrintable(what)); }

private:
    QElapsedTimer m_all, m_step;
    QStringList m_parts;
};

} // namespace timing
} // namespace qb
