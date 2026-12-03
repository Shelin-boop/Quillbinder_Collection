#pragma once
// 0.100.0 (item 135): the engine line of a page that chooses an AI model: the state of the engine package and the two buttons
// that install it (from the project's release, or from a file for a computer without a connection). The same work as the
// first line of AiInstallPanel, as a part of its own, so that a page with the model menus (AiModelForm) can have it.
//
//   The handwriting engine 1.0 is installed.                 [Install Again] [Install from File...]
//
// API: AiEngineBar(engineId) with "ai-engine" or "handwriting-engine"; refresh(); installEngine() and installEngineFromFile()
// for the buttons' work (and the tests); the signal changed() when an engine was installed. The network is used only by the
// button (ui/AiDownloads.h). Audit MODELS-11: while the engine comes in the line shows the progress and a Cancel button (also when the
// dialog is opened again meanwhile); while another download runs the buttons are off and the line says why, and they come back when
// any download ends.
#include <QString>
#include <QWidget>

class QLabel;
class QProgressBar;
class QPushButton;

namespace qb {

class AiEngineBar : public QWidget
{
    Q_OBJECT
public:
    explicit AiEngineBar(const QString &engineId, QWidget *parent = nullptr);
    QString engineId() const { return m_engine; }
    QString message() const;
    void installEngine();
    bool installEngineFromFile(const QString &file);   // asks before an unsigned package

public slots:
    void refresh();

signals:
    void changed();

private:
    void chooseFile();
    void onFinished(const QString &what, bool ok, const QString &message);
    void onProgress(const QString &what, qint64 done, qint64 total);

    QString m_engine;
    QLabel *m_state = nullptr, *m_message = nullptr;
    QPushButton *m_install = nullptr, *m_fromFile = nullptr, *m_cancel = nullptr;
    QProgressBar *m_progress = nullptr;
};

} // namespace qb
