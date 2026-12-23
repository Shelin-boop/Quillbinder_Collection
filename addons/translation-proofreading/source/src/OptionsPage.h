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
class QLineEdit;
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

private slots:
    void refresh();

private:
    struct Row {
        QRadioButton *choose = nullptr;
        QLabel *state = nullptr;
        QProgressBar *bar = nullptr;
        QPushButton *download = nullptr, *remove = nullptr, *folder = nullptr;
    };
    // exactly these models; `choosable`: one of them is chosen (a radio button each), as the setting `key`
    QWidget *modelGroup(const QString &key, const QString &title, const QString &intro, const QStringList &ids, bool choosable);
    QString chosenHere() const;
    bool onlyTranslator() const;
    QString workOf(const QString &id) const;
    void startDownload(const QString &id);
    void fromFolder(const QString &id);
    // 2.1: DeepL (online): the switch, the writer's key, what it means
    QWidget *deepLGroup();
    void refreshDeepL();
    bool freeKeyHere() const;       // the key as it is on the page is one of the free plan
    bool confirmDeepL();            // the question when it is switched on
    void checkDeepLKey();

    TranslateTool *m_tool;
    QPointer<QWidget> m_w;
    QMultiHash<QString, Row> m_rows;   // by model id (1.1: a chat model has a row in both groups)
    QHash<QString, QButtonGroup *> m_groups;
    QCheckBox *m_noDash = nullptr, *m_american = nullptr, *m_curly = nullptr, *m_ellipsis = nullptr;
    QPlainTextEdit *m_replacements = nullptr;
    QLabel *m_replacementErrors = nullptr;
    QSpinBox *m_threads = nullptr, *m_unload = nullptr, *m_pause = nullptr, *m_rest = nullptr;
    QGroupBox *m_removedBox = nullptr;
    QLabel *m_removedText = nullptr;
    QPushButton *m_removedButton = nullptr;
    QWidget *m_engineBox = nullptr;   // 2.1: the program's AI engine, for Hy-MT3 (null: a program without it)
    QLabel *m_engineText = nullptr;
    QLabel *m_aiNote = nullptr;
    QGroupBox *m_deepLBox = nullptr;  // null: a program that cannot keep a key (before 0.110)
    QCheckBox *m_deepL = nullptr;
    QLineEdit *m_deepLKey = nullptr;
    QPushButton *m_deepLCheck = nullptr, *m_deepLRemove = nullptr;
    QLabel *m_deepLState = nullptr, *m_deepLFree = nullptr;
    bool m_deepLRemoved = false;      // Remove Key was pressed: carried out with the other settings (apply)
};

} // namespace tp
