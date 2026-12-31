#pragma once
// The part of a settings page about an AI function's model, for a tool through tool interface 1.3 (ToolHost::aiPanel; Speech
// Transcription). 0.114.0 (cleanup of old options): the engine's line (AiEngineBar, hidden while the engine is in order) above the short
// form of the model (AiModelForm: a menu only where there is a choice, one line, one Download button with its progress). Until 0.113 it
// had a table of its own and two buttons that installed the engine; the whole list is in File > Options > General > AI Models.
#include <QStringList>
#include <QWidget>

namespace qb {

class AiEngineBar;
class AiModelForm;

class AiInstallPanel : public QWidget
{
    Q_OBJECT
public:
    // engineId: "ai-engine" or "handwriting-engine"; kinds: the catalog's kinds of the function
    AiInstallPanel(const QString &engineId, const QStringList &kinds, QWidget *parent = nullptr);

    QString engineId() const;
    QStringList kinds() const;
    AiEngineBar *engineBar() const { return m_bar; }
    AiModelForm *form() const { return m_form; }

public slots:
    void refresh();

signals:
    void changed();   // the engine or a model was installed or removed

private:
    AiEngineBar *m_bar = nullptr;
    AiModelForm *m_form = nullptr;
};

} // namespace qb
