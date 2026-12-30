#pragma once
// The program's side of the writing-tool interface (tools/ToolApi.h) and the
// link between running instances of the program.
//
// One Host per process. It gives the tools what they ask for from the main
// window (MainWindow::tool* functions) or, while the program runs a
// standalone command (--tool <key>, no main window), from nobody.
//
// Instance link: every process listens on a local socket
// $XDG_RUNTIME_DIR/<app id>/<pid>.sock (else /tmp/<app id>-<uid>/). A
// request is one line of JSON, the answer as well:
//   {"cmd":"info"}                 -> {"pid", "title", "file", "standalone", "binder"}
//   {"cmd":"send", "request":{..}} -> {"ok", "error"}     (SendRequest)
//   {"cmd":"run", "key":".."}      -> {"ok"}              (a tool command, e.g. show the scratch pad)
// So the scratch pad of one window can send notes to the project of another
// one, and `--tool scratch-pad.show` finds a scratch pad that is open already.

#include "tools/ToolApi.h"

#include <QJsonObject>
#include <QObject>

class QLocalServer;
class QWidget;

namespace qb {

class MainWindow;

namespace toolhost {

class Host : public QObject, public tools::ToolHost
{
    Q_OBJECT
public:
    static Host &instance();

    // ---- set-up
    void setWindow(MainWindow *w);           // null when the window goes
    MainWindow *mainWindow() const { return m_window; }
    // Gives every loaded tool the host (once).
    void attachTools();
    // Runs a command of a tool ("scratch-pad.show"); false if no tool has it.
    bool runCommand(const QString &key);
    QList<tools::Command> allCommands() const;
    tools::ToolInterface *toolFor(const QString &commandKey) const;
    // Asks every tool to save its work.
    void shutdownTools();
    int openToolWindows() const;
    // Standalone run: the command this process was started for.
    void setStandaloneCommand(const QString &key) { m_standalone = key; }
    QString standaloneCommand() const { return m_standalone; }

    // ---- instance link
    bool startLink();                         // listen; false if that failed (tools still work in this window)
    QString linkPath() const;                 // own socket
    static QString linkDir();
    // A folder for the link's sockets is safe: a folder (not a link) of this user, closed to others
    // (made so when it is ours and open). 0.64.1.
    static bool linkDirSafe(const QString &dir, bool forceInheritance = false);
    // Other running instances (sockets that answer); stale sockets are removed.
    QStringList peers() const;
    static QJsonObject query(const QString &socket, const QJsonObject &request, int timeoutMs = 3000);

    // signals for the tools (ToolHost::events)
    void notifyProjectChanged() { emit projectChanged(); }
    void notifySettingsChanged() { emit settingsChanged(); }
    // 1.5: once for a burst of calls (a queued signal)
    void notifyEditorChanged();
    void notifyProjectDataChanged(const QString &toolId) { emit projectDataChanged(toolId); }
    void notifyProjectClosing() { emit projectClosing(); }
    // 1.5: the commands that have a button in every editor's header (addEditorButton), in their order
    QStringList editorButtons() const { return m_editorButtons; }
    // 1.5: "tooldata/<toolId>/<name>.json" when both parts are allowed, else ""
    static QString projectDataPath(const QString &toolId, const QString &name);

    // ---- tools::ToolHost
    int apiVersion() const override { return 190; }   // 1.9 (0.114.0); 1.8 (0.111.0, issue #104); 1.7 (0.110.0); 1.6 (0.108.0, item 360); 1.5 (item 170); 1.4 (0.100.0); 1.3 (0.99.0)
    QString appName() const override;
    QString appVersion() const override;
    QWidget *window() const override;
    QStringList contentDirs(const QString &kind) const override;
    QString dataDir(const QString &toolId) const override;
    QVariant setting(const QString &toolId, const QString &key, const QVariant &def = QVariant()) const override;
    void setSetting(const QString &toolId, const QString &key, const QVariant &value) override;
    bool hasProject() const override;
    QString projectTitle() const override;
    bool canInsertText() const override;
    bool insertText(const QString &text) override;
    QString selectedText() const override;
    QList<tools::TextDocument> documents(tools::Scope scope) const override;
    int countWords(const QString &text) const override;
    void showDocument(const QString &id) override;
    void searchProject(const QString &text) override;
    QList<tools::ProjectInfo> openProjects() override;
    bool sendToProject(const QString &key, const tools::SendRequest &request, QString *error) override;
    QString commandLine(const QString &commandKey) const override;
    QObject *events() const override { return const_cast<Host *>(this); }
    // 1.1
    void showInspectorTab(const QString &key) override;
    void setCommandState(const QString &commandKey, bool checked, const QString &icon, const QString &toolTip) override;
    void showOptions(const QString &toolId) override;
    // 1.2
    void showMessage(const QString &text, int milliseconds) override;
    // 1.3 (0.99.0): called from any thread (a call from another thread waits for the main thread)
    int aiThreads() const override;
    void modelMessage(bool on) override;
    void keepRunning(const QString &reason, bool on) override;
    void lowerThreadPriority() override;
    tools::ModelDecision requestModelLoad(const QString &id, const QString &displayName, qint64 bytes, const QString &where) override;
    void modelLoaded(const QString &id) override;
    void modelUsed(const QString &id) override;
    void modelUnloaded(const QString &id) override;
    void reportDeviceMemory(const QString &where, qint64 total, qint64 available) override;
    const qbai_api *aiEngine(int version) override;
    int aiPickDevice(const QString &choice, qint64 bytes, QString *where) override;
    QList<QPair<QString, QString>> aiDeviceChoices() override;
    QWidget *aiPanel(const QStringList &kinds, QWidget *parent) override;
    QString aiModelFile(const QString &modelId, const QString &role) const override;
    void showAiModels(const QStringList &kinds, const QString &select) override;
    QStringList projectDataNames(const QString &toolId) const override;
    QByteArray projectData(const QString &toolId, const QString &name) const override;
    bool setProjectData(const QString &toolId, const QString &name, const QByteArray &json, QString *error) override;
    tools::EditorView editorView() const override;
    void addEditorButton(const QString &commandKey) override;
    // Tool API 1.6
    QJsonArray binder() const override;
    tools::TextDocument document(const QString &id) const override;
    // 1.7
    QJsonObject translationServer() const override;
    void showTranslationServer(QWidget *parent) override;
    const qbai_api *translationServerEngine(int version) override;

    // The 1.1 side of a tool (inspector tabs, toolbar buttons, an options section); null for 1.0 tools.
    static tools::ToolExtension *extension(tools::ToolInterface *tool);
    // The 1.3 side of a tool (it unloads its models when asked); null for older tools.
    static tools::ToolModels *models(tools::ToolInterface *tool);
    // 0.100.0 (item 143): the tool's licenses for Help > About (null: the tool brings none)
    static tools::ToolLicenses *licenses(tools::ToolInterface *tool);
    // 0.111.0 (issue #104): the tool's own AI models for the list of all AI models (ui/ToolAiModels.h); null: none, or a tool
    // built before interface 1.8
    static tools::ToolModelStore *modelStore(tools::ToolInterface *tool);
    static tools::ToolModelFiles *modelFiles(tools::ToolInterface *tool);   // 1.9
    // The tool a model id belongs to ("<tool id>:<name>"); null when none is loaded with that id.
    tools::ToolInterface *toolOfModel(const QString &modelId) const;

signals:
    void projectChanged();
    void settingsChanged();
    void editorChanged();
    void projectDataChanged(const QString &toolId);
    void projectClosing();
    void translationServerChanged();   // 1.7

private:
    Host() = default;
    QJsonObject handle(const QJsonObject &request);
    MainWindow *m_window = nullptr;   // cleared by ~MainWindow
    QLocalServer *m_server = nullptr;
    QString m_standalone;
    bool m_attached = false;
    bool m_editorPending = false;
    QStringList m_editorButtons;
};

inline Host &host() { return Host::instance(); }

// Request <-> JSON (also used by the tests).
QJsonObject toJson(const tools::SendRequest &r);
tools::SendRequest sendRequestFromJson(const QJsonObject &o);

} // namespace toolhost
} // namespace qb
