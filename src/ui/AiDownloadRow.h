#pragma once
// 0.114.0 (cleanup of old options): the one line about a model on the page of its function: what is there, and one button that
// downloads what is missing, with the progress and Cancel in the page itself. Before, the pages opened a window of their own for it
// ("Download Window...", "All Models...", "Install Handwriting"), and from File > Options that window could lie behind the page.
//
//   Whisper large-v3-turbo: not downloaded yet. Fits this computer.                          [Download (574 MB)]
//   [===========================                                                       ]                [Cancel]
//   <what is happening, or why it did not work>
//
// API: setModels(ids) names the models of the catalog (core/AiCatalog.h) the page needs now: the missing ones are fetched one after
// the other; setText() is the line's text. setCompanions(kinds): downloads of these kinds are shown as well (the voices and styles of
// Read Aloud, which follow their model by themselves); setExtraBytes(): what follows by itself, for the figure on the button.
// download() is the button's work (it asks first for a model that is for non-commercial use only). The network is used only by the
// button (ui/AiDownloads.h, one download at a time). The signal changed(): a model came in.
// Object names: aiDownloadRow, aiRowState, aiRowDownload, aiRowProgress, aiRowCancel, aiRowMessage.
#include <QStringList>
#include <QWidget>

class QLabel;
class QProgressBar;
class QPushButton;

namespace qb {

class AiDownloadRow : public QWidget
{
    Q_OBJECT
public:
    explicit AiDownloadRow(QWidget *parent = nullptr);

    void setModels(const QStringList &ids);
    QStringList models() const { return m_models; }
    QStringList missing() const;             // of them, what is not downloaded
    void setText(const QString &text);
    QString text() const;
    void setCompanions(const QStringList &kinds) { m_companions = kinds; }
    void setExtraBytes(qint64 bytes);
    QString message() const;
    QLabel *label() const { return m_state; }
    // asks for a model that may be used for non-commercial purposes only; true when it may be downloaded
    static bool licenseAccepted(const QString &modelId, QWidget *parent);

    void download();

public slots:
    void refresh();

signals:
    void changed();

private:
    bool shows(const QString &what) const;   // a download this line shows
    void next();
    void onProgress(const QString &what, qint64 done, qint64 total);
    void onFinished(const QString &what, bool ok, const QString &message);
    void setMessage(const QString &text);

    QStringList m_models, m_companions, m_queue;
    qint64 m_extra = 0;
    QLabel *m_state = nullptr, *m_message = nullptr;
    QPushButton *m_download = nullptr, *m_cancel = nullptr;
    QProgressBar *m_progress = nullptr;
    bool m_waiting = false;                  // the message says that another download is running
};

} // namespace qb
