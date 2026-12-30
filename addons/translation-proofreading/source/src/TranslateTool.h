#pragma once
// The writing tool "Translation and Proofreading" (tool interface 1.1 of Quillbinder): a panel in the inspector
// (input above, controls between, output below) and the same panel in a window of its own (input left, output
// right), a menu entry and a toolbar button, and a section in File > Options where the writer chooses and downloads
// the models.
#include "EngineApi.h"
#include "Jobs.h"
#include "Languages.h"
#include "Logic.h"
#include "ModelStore.h"
#include "ToolApi.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QTimer>

class QMenu;
class QTranslator;
class QWidget;

namespace tp {

class Panel;

class RegisteredEngine;

class TranslateTool : public QObject, public qb::tools::ToolInterface, public qb::tools::ToolExtension, public qb::tools::ToolModels, public qb::tools::ToolLicenses,
                      public qb::tools::ToolModelStore, public qb::tools::ToolModelFiles
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QB_TOOL_IID)
    Q_INTERFACES(qb::tools::ToolInterface qb::tools::ToolExtension qb::tools::ToolModels qb::tools::ToolLicenses qb::tools::ToolModelStore qb::tools::ToolModelFiles)
public:
    TranslateTool();
    ~TranslateTool() override;

    // ToolInterface 1.0
    QString id() const override { return QStringLiteral("translation-proofreading"); }
    QString name() const override { return tr("Translation Helper"); }
    QString version() const override;
    QList<qb::tools::Command> commands() const override;
    void setHost(qb::tools::ToolHost *host) override;
    void run(const QString &commandKey) override;
    QString optionsPage() const override;
    qb::tools::OptionsSection *createOptions(QWidget *parent) override;
    void shutdown() override;
    int openWindows() const override;

    // ToolExtension 1.1
    QList<qb::tools::InspectorTab> inspectorTabs() const override;
    QWidget *createInspectorTab(const QString &key, QWidget *parent) override;
    QList<qb::tools::ToolbarButton> toolbarButtons() const override;
    QMenu *commandMenu(const QString &commandKey) override;
    // short: it stands under an icon in the row of File > Options (the full name is its tool tip)
    QString optionsTitle() const override { return tr("Translation Helper"); }
    QString optionsIcon() const override { return iconPath(); }

    // ToolModels 1.3 (program 0.99.0): the program asks to unload a model of the registry; false while a job uses it
    bool unloadModel(const QString &id) override;

    // ToolModelStore 1.8 (2.2, program 0.111.0): the models in the program's list of all AI models, with this add-on's own downloads.
    // A program without that list never asks. The functions take the dictionary's id, too (2.4).
    QList<qb::tools::AiModel> aiModels() const override;
    bool downloadAiModel(const QString &id, QWidget *parent, QString *why) override;
    QString downloadingAiModel() const override;
    void cancelAiModelDownload() override;
    bool removeAiModel(const QString &id, QString *why) override;
    QObject *aiModelEvents() const override { return const_cast<TranslateTool *>(this); }
    // ToolModelFiles 1.9 (2.4, program 0.114.0): the dictionary in the same list, and the files of a model from a folder
    QList<qb::tools::AiModel> aiData() const override;
    bool importAiModel(const QString &id, const QString &folder, QString *why) override;
    bool isDictionary(const QString &id) const { return m_store.model(id) && !aiModel(id); }
    // the models in the order the add-on shows them, the best one first
    static QStringList modelOrder();

    // ---- for the panel and the options
    // 1.6: the program's model registry and shared cores setting are used when the host says 1.3 or later; a program with
    // 1.2 keeps the add-on's own threads and its own unload timer, as 1.5 did
    bool hostHasRegistry() const { return m_host && m_host->apiVersion() >= 130; }
    static QString registryId(const QString &modelId) { return QStringLiteral("translation-proofreading:") + modelId; }
    qb::tools::ToolHost *host() const { return m_host; }
    ModelStore *store() { return &m_store; }
    QVariant setting(const QString &key, const QVariant &def = QVariant()) const;
    void setSetting(const QString &key, const QVariant &value);
    Rules rules() const;
    int threads() const;           // 1.1: one core is left free by default; 1.6 with a 1.3 host: the shared setting (aiThreads)
    // 1.1: why the model cannot be loaded into the slot now (too little free memory), or empty
    QString loadProblem(const QString &slot, const QString &modelId);
    static void lowerPriority();   // the calling thread (and the threads it starts) at a low priority
    // The language of the program (QB_LANGUAGE, else its setting "app/language", else the system's): the language of the
    // add-on's own texts; English when it has no translation.
    QString language() const { return m_language; }
    // 2.1: the model for a writer who chose none: Hy-MT3 7B, which gets the meaning right most often; Qwen3 1.7B on a computer
    // that has no room for it beside the system and the other programs, and in a program without the AI engine
    QString standardModel() const;
    // the model chosen in File > Options > Translation Helper (none: the standard one), downloaded or not
    QString chosenModel() const;
    // 2.0: one model is in use at a time: the chosen one; another one that is downloaded while the chosen one cannot be used (its
    // files or the AI engine are missing: missingForChosen says so); empty: none is downloaded
    QString helperModel() const;
    QString missingForChosen() const;
    // 2.1: the model that proofreads: the helper's own, or, when that one only translates (Hy-MT3), Qwen3 4B or 1.7B, whichever is
    // downloaded (the better one first); empty: none
    QString proofreadingModel() const;
    // 2.1: the program's AI engine is installed with the part a .gguf model needs (looked up in its folder, nothing is loaded)
    bool languageEngineInstalled() const;
    // 2.1: the writer's own translation server (tool interface 1.7): the one this device is paired with (its name, its model; empty:
    // none, or a program without it), and whether the translations are made there (the writer's switch, and a server is there).
    // Proofreading and the lists of a word stay on this computer.
    bool hostHasServer() const { return m_host && m_host->apiVersion() >= 170; }
    QJsonObject server() const { return hostHasServer() ? m_host->translationServer() : QJsonObject(); }
    bool serverOn() const { return hostHasServer() && setting(QStringLiteral("server"), false).toBool() && !server().isEmpty(); }
    void setServerOn(bool on);
    ModelFiles serverModel() const;
    QString serverTitle() const;    // "Hy-MT3 7B (Tencent) on Tower"
    // the downloaded dictionaries, by language ("de" ...; English has none: WordNet is built in)
    QHash<QString, QString> dictionaries() const;
    QString dictionaryFile(const QString &lang) const;   // or empty when it is not downloaded
    // the one queue every job goes through (Jobs.h): one job at a time, every job can be stopped
    JobQueue *jobs() { return &m_jobs; }
    // 2.0 (TRANSLATION-4): the lookups of a clicked word (dictionaries, WordNet, spelling) run in a queue of their own: they never
    // wait for the model's work and never stop it, and the window's thread never does them
    JobQueue *lookups() { return &m_lookups; }
    // reads the English data in the queue's thread (the first panel does this when it is made)
    void warmUp();
    // 2.0: models of the earlier versions (CoEdIT, OPUS-MT) that are still on the disk, to offer for removal
    struct RemovedModel {
        QString id, title, dir;
        qint64 bytes = 0;
        bool isLink = false;    // a link to a folder somewhere else: removing it removes the link only
    };
    QList<RemovedModel> removedModels() const;
    bool removeRemovedModels(QString *error = nullptr);   // all of them
    // the text for Help > About > AI Models: the models, the engine, the data (kept in one place so that it can move)
    QString licenseText() const override;   // (qb::tools::ToolLicenses 1.4: the program shows it in Help > About)
    // the settings of version 1.6 moved to the ones of 2.0 (once, when the program gives the settings)
    void migrateSettings();
    bool migrated() const { return m_migrated; }
    // a panel changed a setting: the other panels show it too
    void panelSettingsChanged(Panel *from);
    void openWindow(Panel *from = nullptr);       // the separate window; it takes the panel's text and result over
    void showInspector(Panel *from = nullptr);    // the inspector tab; it takes the window's panel over, the window closes
    Panel *inspectorPanel() const;
    Panel *windowPanel() const;
#ifdef TP_TEST_SWITCHES
    void setEngineForTest(EngineInterface *engine) { m_engine = engine; }   // a stand-in for the checks
#endif
    // The engine (loaded on first use); null with *error when it cannot be loaded.
    EngineInterface *engine(QString *error);
    void touchEngine();            // after work: the models are freed after a while without work (1.4: 15 minutes, a setting;
                                   // 1.6 with a 1.3 host: the program's rule, this does nothing)
    int unloadMinutes() const;     // 1.4: 0 = never
    int unloadIntervalMs() const;
    static QString unloadMessage();   // 1.4: "Model unloaded, RAM usage minimal"
    bool unloadTimerActive() const { return m_unloadTimer.isActive(); }
    QString addonDir() const;      // the add-on's folder "translation-proofreading"
    QString iconPath() const;
    void showOptions();
    void settingsApplied();        // File > Options was applied: panels take the new settings

    void updateCommandState();     // the add-on's icon and the window's on/off state on its menu entries

    // kWindow is the command's key since 1.0 (toolbars refer to it); since 2.0 it opens the inspector tab
    static const QString kWindow, kInspector, kTab;

signals:
    void settingsChangedSignal();
    // 1.4: a loaded model was freed after the waiting time: the text and how long the program should show it (ms)
    void modelsUnloaded(const QString &message, int milliseconds);
    // 2.2: aiModelEvents(): a model's download and its end, and the models on this computer changed
    void progress(const QString &id, qint64 done, qint64 total);
    void finished(const QString &id, bool ok, const QString &message);
    void changed();

private slots:
    void showServerState();

private:
    void installTranslations();
    EngineInterface *wrapped();
    const CatalogModel *aiModel(const QString &id) const;   // null for the dictionary
    qb::tools::AiModel described(const CatalogModel &m, const QString &function) const;

    qb::tools::ToolHost *m_host = nullptr;
    ModelStore m_store;
    EngineInterface *m_engine = nullptr;           // the engine itself (2.1: EngineChoice over both engines)
    RegisteredEngine *m_registered = nullptr;      // 1.6: with a 1.3 host, what engine() gives: it reports to the registry
    QString m_engineError;
    QTimer m_unloadTimer;
    QList<QPointer<Panel>> m_panels;
    QPointer<QWidget> m_window;
    QPointer<QMenu> m_menu;
    QString m_language = QStringLiteral("en");
    QTranslator *m_translator = nullptr;
    JobQueue m_jobs;
    JobQueue m_lookups;
    bool m_migrated = false;
    bool m_warmed = false;
};

} // namespace tp
