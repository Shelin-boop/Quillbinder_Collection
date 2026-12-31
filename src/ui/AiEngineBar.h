#pragma once
// 0.100.0 (item 135): the engine line of a page that uses an AI model. 0.114.0 (cleanup of old options): the engines are parts of the
// program (core/Addons.h, bundledIds()), so there is nothing to install any more: the line is hidden as long as the engine is in
// order, and it has no buttons. It is there
//   - while the engine is switched off (it names the Add-on Manager, where its tick is),
//   - when the engine is missing or damaged: then the engine is put back at once from the program's own files, without a connection
//     (AiDownloads::installEngine()), and the line says so, or why it did not work,
//   - when a new engine is used only after a restart.
//
// API: AiEngineBar(engineId) with "ai-engine", "handwriting-engine" or "voice-engine"; refresh(); stateText(); the signal changed()
// when an engine was put back. Object names: aiEngineBar, aiEngineState.
#include <QString>
#include <QWidget>

class QLabel;

namespace qb {

class AiEngineBar : public QWidget
{
    Q_OBJECT
public:
    explicit AiEngineBar(const QString &engineId, QWidget *parent = nullptr);
    QString engineId() const { return m_engine; }
    QString stateText() const;   // "" while the engine is in order

public slots:
    void refresh();

signals:
    void changed();

private:
    void onFinished(const QString &what, bool ok, const QString &message);

    QString m_engine;
    QString m_problem;           // why it could not be put back
    QLabel *m_state = nullptr;
};

} // namespace qb
