#pragma once
// The add-on's section in File > Options: which models to use (and their download), the writer's rules, speed.
#include "ToolApi.h"

#include <QHash>
#include <QObject>
#include <QPointer>

class QButtonGroup;
class QCheckBox;
class QGroupBox;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QWidget;

namespace tp {

class TranslateTool;

class OptionsPage : public QObject, public qb::tools::OptionsSection
{
    Q_OBJECT
public:
    OptionsPage(TranslateTool *tool, QWidget *parent);
    QWidget *widget() override { return m_w; }
    void apply() override;

    // for the tests
    void download(const QString &id) { startDownload(id); }

    // The question before the download of a model (or the dictionary) whose license needs a yes, over `parent`; asked once, the yes
    // is kept. True: go on. (2.2: also for the program's list of all AI models.)
    static bool acceptLicense(TranslateTool *tool, const QString &id, QWidget *parent);

private slots:
    void refresh();

private:
    struct Row {
        QRadioButton *choose = nullptr;
        QLabel *state = nullptr;
    };
    // 2.4: one line for the download of what is still missing: what it is, one button (Stop while it runs), the progress. Removing and
    // the files from a folder are in the program's list of all AI models (File > Options > General > AI Models)
    struct Line {
        QWidget *widget = nullptr;
        QLabel *text = nullptr;
        QPushButton *button = nullptr;
        QProgressBar *bar = nullptr;
        QString message;   // the end of a download that failed, until the next one ...
        QString messageOf; // ... of this model (another one chosen has its own line)
    };
    // exactly these models; `choosable`: one of them is chosen (a radio button each), as the setting `key`
    QWidget *modelGroup(const QString &key, const QString &title, const QString &intro, const QStringList &ids, bool choosable);
    Line makeLine(QWidget *parent, const QString &name);
    void refreshLine(Line &line, bool dictionaries);
    QString missingModel(bool *forProofreading = nullptr) const;
    QString missingDictionary() const;
    QString chosenHere() const;
    bool onlyTranslator() const;
    QString workOf(const QString &id) const;
    void startDownload(const QString &id);

    TranslateTool *m_tool;
    QPointer<QWidget> m_w;
    QMultiHash<QString, Row> m_rows;   // by model id (1.1: a chat model has a row in both groups)
    Line m_modelLine, m_dictionaryLine;
    QHash<QString, QButtonGroup *> m_groups;
    QCheckBox *m_noDash = nullptr, *m_american = nullptr, *m_curly = nullptr, *m_ellipsis = nullptr;
    QPlainTextEdit *m_replacements = nullptr;
    QLabel *m_replacementErrors = nullptr;
    QSpinBox *m_threads = nullptr, *m_unload = nullptr, *m_pause = nullptr, *m_rest = nullptr;
    QGroupBox *m_removedBox = nullptr;
    QLabel *m_removedText = nullptr;
    QPushButton *m_removedButton = nullptr;
    QWidget *m_engineBox = nullptr;   // 2.1: the program's AI engine, for Hy-MT3 (null: a program without it)
    // 2.1: the writer's own translation server (tool interface 1.7)
    void refreshServer();
    QCheckBox *m_useServer = nullptr;
    QLabel *m_serverText = nullptr;
    QLabel *m_engineText = nullptr;
    QString m_progressOf;   // 2.2: the download whose progress is shown (it may have been started in the program's list)
};

} // namespace tp
