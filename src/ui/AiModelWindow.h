#pragma once
// 0.100.0 (item 135): the download window of the AI models: one table of the catalog's models with what each takes on the disk
// and in memory, whether it fits this computer, its state, the buttons Download, Remove and Cancel with the progress, and below
// it the files that removed models left behind (core/AiModelInfo.h) with a button that removes them.
//
//   +----------------------------------------------------------------------------------------------+
//   | Model              | Function | Size on disk | Memory | This computer | State                  |
//   +----------------------------------------------------------------------------------------------+
//   <summary, credit, license and the fit of the selected model>
//   [Download] [Remove]                                              [=====progress=====] [Cancel]
//   Files of removed models: <name, size> ...                                [Remove These Files]
//                                                                                          [Close]
//
// API for a page (the model menus AiModelForm open it themselves; another page may do it by hand):
//   AiModelWindow::open(kinds, parent, select)   shows the window for the catalog kinds ("tts", "asr", "handwriting",
//       "wordlist"; an empty list: the models of every function, the voice and style packs left out, which come with their
//       model, and since 0.111.0 (issue #104) the models that add-ons bring themselves, ui/ToolAiModels.h: their id is
//       "<tool id>:<model id>") and selects a model; one window per list of kinds, shown again when it is open. It is shown beside its page
//       (not modal) unless the page's own window is modal (File > Options, a dialog): then it blocks that window only.
//   AiModelWindow(kinds, parent)                 the window itself (the tests make their own)
//   selectModel(id), selectedModel(), downloadSelected(), removeSelected(), removeLeftovers(), refresh()
//   setConfirmRemove(false)                      no question before a removal (the tests)
//   signal changed()                             a model was downloaded or removed
//   counts()                                     how many models there are in the window of every function, and how many are downloaded
// The network is used only by the Download button (ui/AiDownloads.h, one download at a time, resumed after a stop).
#include <QDialog>
#include <QPointer>
#include <QStringList>

class QDialogButtonBox;
class QGroupBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QTreeWidget;

namespace qb {

class AiModelWindow : public QDialog
{
    Q_OBJECT
public:
    explicit AiModelWindow(const QStringList &kinds, QWidget *parent = nullptr);
    static AiModelWindow *open(const QStringList &kinds, QWidget *parent, const QString &select = QString());
    struct Counts { int all = 0, downloaded = 0; };
    static Counts counts();

    QStringList kinds() const { return m_kinds; }
    QStringList modelIds() const;             // the rows, in order
    QString selectedModel() const;
    void selectModel(const QString &id);
    QString rowText(const QString &id, int column) const;   // the table's text (columns: 0 model ... 5 state)
    int leftoverCount() const;                 // the rows of the removed models' files
    QString message() const;
    QString outdatedText() const;              // 0.111.0: the add-ons that are too old to name their models ("": none)
    bool isBusy() const;
    void setConfirmRemove(bool on) { m_confirm = on; }

    void downloadSelected();
    void removeSelected();
    void removeLeftovers();                    // the ticked ones, after a question (default No) unless setConfirmRemove(false)
    QStringList leftoverTicked() const;        // the paths of the ticked rows
    void setLeftoverTicked(const QString &label, bool on);

public slots:
    void refresh();

signals:
    void changed();

private:
    void showDetail();
    void updateLeftoverButton();
    void onProgress(const QString &what, qint64 done, qint64 total);
    void onFinished(const QString &what, bool ok, const QString &message);
    void setBusy(bool on, const QString &what = QString());

    QStringList m_kinds;
    QTreeWidget *m_models = nullptr;
    QLabel *m_detail = nullptr, *m_message = nullptr, *m_outdated = nullptr;
    QPushButton *m_download = nullptr, *m_remove = nullptr, *m_cancel = nullptr, *m_removeLeft = nullptr;
    QProgressBar *m_progress = nullptr;
    QGroupBox *m_leftBox = nullptr;
    QTreeWidget *m_left = nullptr;
    QString m_running;                         // the download whose progress is shown
    bool m_confirm = true;
    bool m_refreshingLeft = false;
};

} // namespace qb
