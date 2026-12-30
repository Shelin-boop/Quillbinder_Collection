#pragma once
// 0.114.0 (cleanup of old options): the one place for the AI models, voices and dictionaries: this list is a part of the page File >
// Options > General > AI Models. It was a window of its own (AiModelWindow, 0.100.0, item 135; "AI Models" and "All AI Models"), which
// could open behind the options. One table of everything that can be downloaded, with what each takes on the disk and in memory, whether
// it fits this computer, its state, the buttons Download, From Folder and Remove, Cancel with the progress, and below it the files that
// removed models left behind (core/AiModelInfo.h) with a button that removes them.
//
//   +----------------------------------------------------------------------------------------------+
//   | Model              | Function | Size on disk | Memory | This computer | State                  |
//   +----------------------------------------------------------------------------------------------+
//   <summary, credit, license and the fit of the selected model>
//   [Download] [From Folder...] [Remove]                             [=====progress=====] [Cancel]
//   [Transcription Model...]                        (what a writing tool offers here, Command::place "ai-models")
//   Files of removed models: <name, size> ...                                [Remove These Files]
//
// In it: the program's catalog (core/AiCatalog.h; since 0.114.0 with the voices and styles of Read Aloud, which come by themselves with
// their model but can be fetched and removed here), the models that writing tools bring themselves and, since 0.114.0, what they download
// beside them (the Translation Helper's dictionaries; ui/ToolAiModels.h: their id is "<tool id>:<id>").
// OptionsDialog::showAiModels(parent, select) opens the page.
//
// API:
//   AiModelList(kinds, parent)                   kinds: the catalog's kinds to list; empty: everything
//   selectModel(id), selectedModel(), downloadSelected(), importSelected(folder), removeSelected(), removeLeftovers(), refresh()
//   setConfirmRemove(false)                      no question before a removal (the tests)
//   signal changed()                             a model was downloaded or removed
// The network is used only by the Download button (ui/AiDownloads.h, one download at a time, resumed after a stop).
#include <QStringList>
#include <QWidget>

class QGroupBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QTreeWidget;

namespace qb {

class AiModelList : public QWidget
{
    Q_OBJECT
public:
    explicit AiModelList(const QStringList &kinds, QWidget *parent = nullptr);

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
    void importSelected(const QString &folder);   // its files from a folder (the button "From Folder..." asks for it)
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
    void setBusy(bool on, const QString &what = QString(), bool fromFolder = false);
    void chooseFolder();

    QStringList m_kinds;
    QTreeWidget *m_models = nullptr;
    QLabel *m_detail = nullptr, *m_message = nullptr, *m_outdated = nullptr;
    QPushButton *m_download = nullptr, *m_folder = nullptr, *m_remove = nullptr, *m_cancel = nullptr, *m_removeLeft = nullptr;
    QProgressBar *m_progress = nullptr;
    QGroupBox *m_leftBox = nullptr;
    QTreeWidget *m_left = nullptr;
    QString m_running;                         // the download whose progress is shown
    bool m_confirm = true;
    bool m_refreshingLeft = false;
};

} // namespace qb
