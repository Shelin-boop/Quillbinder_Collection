#pragma once
// The model's side of the server: one question after the other, in a thread of its own. ServerCore hands the questions in and gets
// the answers in its own thread. EngineWorker (EngineWorker.h) runs the real model; the checks have a stand-in.
#include <QByteArray>
#include <QList>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QStringList>

#include <atomic>
#include <memory>

namespace qbts {

struct Question {
    quint64 key = 0;                 // ServerCore's own number
    QByteArray text, begin;          // UTF-8
    QList<QByteArray> banned;
    int maxPieces = 0, lines = 0, choices = 0;
    std::shared_ptr<std::atomic_bool> stop = std::make_shared<std::atomic_bool>(false);
};

class Worker : public QObject
{
    Q_OBJECT
public:
    enum class State { NoModel, Resting, Loading, Ready, Problem };
    Q_ENUM(State)
    using QObject::QObject;

    virtual State state() const = 0;
    virtual QString modelTitle() const = 0;    // "Hy-MT3 7B (Tencent)"
    virtual QString modelPrompt() const = 0;   // how the model is asked ("hy-mt")
    // loads the model unless it is loaded (a device has connected: its first question comes soon)
    virtual void wake() = 0;
    // frees the model's memory
    virtual void rest() = 0;
    // one at a time: the next one after answered()
    virtual void ask(const Question &q) = 0;

signals:
    void stateChanged();
    // code: empty with answers, a code of Wire.h (fail) without; a question that was stopped comes back with "STOPPED"
    void answered(quint64 key, const QStringList &answers, const QString &code);
};

} // namespace qbts

Q_DECLARE_METATYPE(qbts::Question)
