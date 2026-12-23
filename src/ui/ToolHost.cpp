#include "ui/ToolHost.h"
#include "core/collab/JoinCode.h"
#include "ui/JoinLinks.h"

#include "AppInfo.h"
#include "compile/PluginManager.h"
#include "core/Addons.h"
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/KeepAlive.h"
#include "core/Launcher.h"
#include "core/ModelMemory.h"
#include "core/PathSafety.h"
#include "core/Paths.h"
#include "core/Platform.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/Vault.h"
#include "core/Timing.h"
#include "text/TextUtil.h"
#include "ui/AiEngineBar.h"
#include "ui/AiInstallPanel.h"
#include "ui/AiModelWindow.h"
#include "ui/MainWindow.h"
#include "ui/SecretPlace.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QRegularExpression>
#include <QThread>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

#include <csignal>
#include <type_traits>
#include <cstdio>
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

namespace qb {
namespace toolhost {

namespace {

// Windows 0.106.0 (item 312, found by X-04's Windows form): the token's user and the default owner of what it makes (an administrator's
// on Windows Server: the Administrators group)
QByteArray tokenSid(TOKEN_INFORMATION_CLASS what)
{
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok))
        return QByteArray();
    DWORD len = 0;
    GetTokenInformation(tok, what, nullptr, 0, &len);
    QByteArray buf(int(len), 0);
    QByteArray sid;
    if (len && GetTokenInformation(tok, what, buf.data(), len, &len)) {
        PSID p = what == TokenUser ? reinterpret_cast<TOKEN_USER *>(buf.data())->User.Sid : reinterpret_cast<TOKEN_OWNER *>(buf.data())->Owner;
        sid = QByteArray(reinterpret_cast<const char *>(p), int(GetLengthSid(p)));
    }
    CloseHandle(tok);
    return sid;
}

bool sameSid(PSID a, const QByteArray &b) { return a && !b.isEmpty() && EqualSid(a, PSID(b.constData())); }

bool wellKnown(PSID sid, WELL_KNOWN_SID_TYPE type)
{
    BYTE buf[SECURITY_MAX_SID_SIZE];
    DWORD n = sizeof buf;
    return CreateWellKnownSid(type, nullptr, buf, &n) && EqualSid(sid, buf);
}

// the folder only for this user and SYSTEM, nothing inherited (as mode 0700 on Linux)
bool closeToUser(const std::wstring &path, const QByteArray &user)
{
    BYTE system[SECURITY_MAX_SID_SIZE];
    DWORD n = sizeof system;
    if (user.isEmpty() || !CreateWellKnownSid(WinLocalSystemSid, nullptr, system, &n))
        return false;
    EXPLICIT_ACCESSW ea[2] = {};
    for (int i = 0; i < 2; ++i) {
        ea[i].grfAccessPermissions = GENERIC_ALL;
        ea[i].grfAccessMode = SET_ACCESS;
        ea[i].grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
        ea[i].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[i].Trustee.TrusteeType = TRUSTEE_IS_UNKNOWN;
    }
    ea[0].Trustee.ptstrName = reinterpret_cast<LPWSTR>(const_cast<char *>(user.constData()));
    ea[1].Trustee.ptstrName = reinterpret_cast<LPWSTR>(system);
    PACL acl = nullptr;
    if (SetEntriesInAclW(2, ea, nullptr, &acl) != ERROR_SUCCESS)
        return false;
    const DWORD rc = SetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
                                           DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr, nullptr, acl, nullptr);
    LocalFree(acl);
    return rc == ERROR_SUCCESS;
}

} // namespace

Host &Host::instance()
{
    static Host *h = new Host; // lives until the process ends (tools keep the pointer)
    return *h;
}

void Host::setWindow(MainWindow *w)
{
    m_window = w;
}

void Host::attachTools()
{
    if (m_attached)
        return;
    m_attached = true;
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        t->setHost(this);
}

QList<tools::Command> Host::allCommands() const
{
    QList<tools::Command> out;
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        out << t->commands();
    return out;
}

tools::ToolInterface *Host::toolFor(const QString &commandKey) const
{
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        for (const tools::Command &c : t->commands())
            if (c.key == commandKey)
                return t;
    return nullptr;
}

bool Host::runCommand(const QString &key)
{
    tools::ToolInterface *t = toolFor(key);
    if (!t)
        return false;
    attachTools();
    t->run(key);
    return true;
}

void Host::shutdownTools()
{
    // 0.100.0 (STF4c): the model registry's work thread and the engine's load end first: an unload under way may still ask a
    // tool (its ToolModels), and the program must not end while a thread is inside the AI engine
    modelmem::ModelMemory::instance().shutdown();
    ai::Engine::instance().shutdown();
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        t->shutdown();
}

int Host::openToolWindows() const
{
    int n = 0;
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        n += t->openWindows();
    return n;
}

// ------------------------------------------------------------------ ToolHost

QString Host::appName() const { return QStringLiteral(QB_APP_NAME); }
QString Host::appVersion() const { return QStringLiteral(QB_APP_VERSION); }

QWidget *Host::window() const
{
    return m_window;
}

QStringList Host::contentDirs(const QString &kind) const
{
    QStringList dirs = addons::contentDirs(kind);
    // developers: extra data folders (QB_TOOL_DATA=<dir>, which holds <kind>/ sub-folders)
    for (const QString &d : qEnvironmentVariable("QB_TOOL_DATA").split(QDir::listSeparator(), Qt::SkipEmptyParts)) {
        const QString sub = QDir(d).filePath(kind);
        if (QFileInfo(sub).isDir())
            dirs.prepend(QDir::cleanPath(sub));
    }
    dirs.removeDuplicates();
    return dirs;
}

QString Host::dataDir(const QString &toolId) const
{
    const QString d = qb::dataDir() + QLatin1String("/tools/") + toolId;
    QDir().mkpath(d);
    return d;
}

QVariant Host::setting(const QString &toolId, const QString &key, const QVariant &def) const
{
    QSettings s;
    return s.value(QStringLiteral("tools/%1/%2").arg(toolId, key), def);
}

void Host::setSetting(const QString &toolId, const QString &key, const QVariant &value)
{
    QSettings s;
    s.setValue(QStringLiteral("tools/%1/%2").arg(toolId, key), value);
}

bool Host::hasProject() const { return m_window && m_window->project(); }
QString Host::projectTitle() const { return m_window ? m_window->toolProjectTitle() : QString(); }
bool Host::canInsertText() const { return m_window && m_window->toolCanInsert(); }
bool Host::insertText(const QString &text) { return m_window && m_window->toolInsertText(text); }
QString Host::selectedText() const { return m_window ? m_window->toolSelectedText() : QString(); }

QList<tools::TextDocument> Host::documents(tools::Scope scope) const
{
    return m_window ? m_window->toolDocuments(scope) : QList<tools::TextDocument>();
}

// Tool API 1.6: the current project's binder and one document.
QJsonArray Host::binder() const
{
    if (!m_window || !m_window->project())
        return {};
    return m_window->toolProjectInfo().value(QStringLiteral("binder")).toArray();
}

tools::TextDocument Host::document(const QString &id) const
{
    return m_window ? m_window->toolDocument(id) : tools::TextDocument();
}

int Host::countWords(const QString &text) const { return text::countWords(text); }

void Host::showDocument(const QString &id)
{
    if (m_window)
        m_window->toolShowDocument(id);
}

void Host::searchProject(const QString &text)
{
    if (m_window)
        m_window->toolSearch(text);
}

// ---- 1.7 (0.110.0): a tool's secret, where this device keeps its secrets (SecretPlace.h)

QString Host::secretEntry(const QString &toolId, const QString &name)
{
    static const QRegularExpression allowed(QStringLiteral("^[A-Za-z0-9_-]{1,40}$"));
    return allowed.match(toolId).hasMatch() && allowed.match(name).hasMatch() ? QStringLiteral("Tool %1: %2").arg(toolId, name) : QString();
}

QString Host::secret(const QString &toolId, const QString &name, QString *error)
{
    if (error)
        error->clear();
    const QString entry = secretEntry(toolId, name);
    if (entry.isEmpty())
        return QString();
    QByteArray value;
    QString why;
    const crypto::KeyStore::Status st = crypto::KeyStore::system().read(entry, &value, &why);
    if (st == crypto::KeyStore::Status::Ok)
        return QString::fromUtf8(value);
    if (st != crypto::KeyStore::Status::NotFound && error)
        *error = why.isEmpty() ? QCoreApplication::translate("ToolHost", "The place where this device keeps its passwords could not be opened.") : why;
    return QString();
}

bool Host::setSecret(const QString &toolId, const QString &name, const QString &value, QString *error)
{
    if (error)
        error->clear();
    const QString entry = secretEntry(toolId, name);
    if (entry.isEmpty())
        return false;
    // the names (not the values) of the tools' secrets, so that a change of the place takes them along
    QSettings s;
    const QString list = QStringLiteral("tools/secretEntries");
    QStringList names = s.value(list).toStringList();
    QString why;
    crypto::KeyStore::Status st;
    if (value.isEmpty()) {
        st = names.contains(entry) ? crypto::KeyStore::system().remove(entry, &why) : crypto::KeyStore::Status::NotFound;
        if (st == crypto::KeyStore::Status::NotFound)
            st = crypto::KeyStore::Status::Ok;
        if (st == crypto::KeyStore::Status::Ok)
            names.removeAll(entry);
    } else {
        QWidget *over = QApplication::activeModalWidget();   // (File > Options is open: the question belongs in front of it)
        if (!secretplace::ask(over ? over : m_window))
            return false;   // (canceled)
        st = crypto::KeyStore::system().write(entry, value.toUtf8(), &why);
        if (st == crypto::KeyStore::Status::Ok && !names.contains(entry))
            names << entry;
    }
    if (st == crypto::KeyStore::Status::Ok) {
        s.setValue(list, names);
        return true;
    }
    if (error)
        *error = why.isEmpty() ? QCoreApplication::translate("ToolHost", "The place where this device keeps its passwords could not be opened.") : why;
    return false;
}

QList<tools::ProjectInfo> Host::openProjects()
{
    QList<tools::ProjectInfo> out;
    auto add = [&out](const QJsonObject &o, const QString &key, bool self) {
        if (o.value(QStringLiteral("title")).toString().isEmpty())
            return; // an instance without a project (start window, standalone tool)
        tools::ProjectInfo pi;
        pi.key = key;
        pi.title = o.value(QStringLiteral("title")).toString();
        pi.file = o.value(QStringLiteral("file")).toString();
        pi.binder = o.value(QStringLiteral("binder")).toArray();
        pi.thisWindow = self;
        out << pi;
    };
    if (m_window && m_window->project())
        add(m_window->toolProjectInfo(), QStringLiteral("self"), true);
    for (const QString &peer : peers())
        add(query(peer, QJsonObject{{QStringLiteral("cmd"), QStringLiteral("info")}}), peer, false);
    // the same project open twice is not possible (lock file), so titles may repeat only for different files
    return out;
}

bool Host::sendToProject(const QString &key, const tools::SendRequest &request, QString *error)
{
    if (key == QLatin1String("self")) {
        if (!m_window || !m_window->project()) {
            if (error)
                *error = tr("No project is open in this window.");
            return false;
        }
        return m_window->receiveFromTool(request, error);
    }
    const QJsonObject reply = query(key, QJsonObject{{QStringLiteral("cmd"), QStringLiteral("send")},
                                                    {QStringLiteral("request"), toJson(request)}},
                                    30000);
    if (reply.isEmpty()) {
        if (error)
            *error = tr("The other window did not answer (it may have been closed).");
        return false;
    }
    if (!reply.value(QStringLiteral("ok")).toBool()) {
        if (error)
            *error = reply.value(QStringLiteral("error")).toString();
        return false;
    }
    return true;
}

QString Host::commandLine(const QString &commandKey) const
{
    // the AppImage when running from one (the installed program update starts through it as well)
    QString exe = qEnvironmentVariable("APPIMAGE");
    if (exe.isEmpty())
        exe = QCoreApplication::applicationFilePath();
    exe = QDir::toNativeSeparators(launcher::startProgram()); // the built-in program, also when an update runs
    QString quoted = exe;
    if (quoted.contains(QLatin1Char(' ')))
        quoted = QLatin1Char('"') + quoted + QLatin1Char('"');
    return QStringLiteral("%1 --tool %2").arg(quoted, commandKey);
}

// ------------------------------------------------------------------ 1.1 (0.61)

void Host::showInspectorTab(const QString &key)
{
    if (m_window)
        m_window->toolShowInspectorTab(key);
}

void Host::setCommandState(const QString &commandKey, bool checked, const QString &icon, const QString &toolTip)
{
    if (m_window)
        m_window->toolSetCommandState(commandKey, checked, icon, toolTip);
}

void Host::showOptions(const QString &toolId)
{
    if (m_window)
        m_window->toolShowOptions(toolId);
}

// ------------------------------------------------------------------ 1.2 (0.94.0)

void Host::showMessage(const QString &text, int milliseconds)
{
    if (m_window)
        m_window->showMessage(text, milliseconds);
}

// ------------------------------------------------------------------ 1.3 (0.99.0)

namespace {
// The registry belongs to the main thread: a call from a worker thread waits for it. 0.100.0 (STF4): with QB_TIMING, a line
// per call says how long the calling thread waited and how much of that the window thread spent on the call itself.
template <typename F>
auto onMainThread(QObject *context, const char *what, F fn) -> decltype(fn())
{
    using R = decltype(fn());
    if (!QCoreApplication::instance() || QThread::currentThread() == QCoreApplication::instance()->thread())
        return fn();
    const bool timed = timing::enabled();
    QElapsedTimer waited;
    if (timed)
        waited.start();
    qint64 ran = 0;
    auto timedFn = [&fn, &ran, timed]() -> R {
        QElapsedTimer t;
        if (timed)
            t.start();
        if constexpr (std::is_void_v<R>) {
            fn();
            ran = timed ? t.elapsed() : 0;
        } else {
            R r = fn();
            ran = timed ? t.elapsed() : 0;
            return r;
        }
    };
    auto done = [&] {
        if (timed)
            timing::print(QStringLiteral("registry %1 %2 ms: window thread %3, from a tool").arg(QLatin1String(what)).arg(waited.elapsed()).arg(ran));
    };
    if constexpr (std::is_void_v<R>) {
        QMetaObject::invokeMethod(context, timedFn, Qt::BlockingQueuedConnection);
        done();
    } else {
        R r{};
        QMetaObject::invokeMethod(context, [&r, &timedFn] { r = timedFn(); }, Qt::BlockingQueuedConnection);
        done();
        return r;
    }
}
} // namespace

int Host::aiThreads() const
{
    return modelmem::ModelMemory::instance().aiThreads();
}

void Host::modelMessage(bool on)
{
    onMainThread(this, "modelMessage", [on] {
        auto &mm = modelmem::ModelMemory::instance();
        if (on)
            mm.changeBegin();
        else
            mm.changeEnd();
    });
}

void Host::keepRunning(const QString &reason, bool on)
{
    keepalive::set(reason, on);
}

void Host::lowerThreadPriority()
{
    modelmem::ModelMemory::lowerThreadPriority();
}

tools::ToolInterface *Host::toolOfModel(const QString &modelId) const
{
    const QString toolId = modelId.section(QLatin1Char(':'), 0, 0);
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        if (t->id() == toolId)
            return t;
    return nullptr;
}

tools::ModelDecision Host::requestModelLoad(const QString &id, const QString &displayName, qint64 bytes, const QString &where)
{
    // the unloader of a tool's model may run in the registry's work thread (STF4b): ToolModels::unloadModel from any thread
    auto unloader = [this](const QString &modelId) {
        tools::ToolInterface *t = toolOfModel(modelId);
        tools::ToolModels *m = t ? models(t) : nullptr;
        return m ? m->unloadModel(modelId) : false;
    };
    auto &mm = modelmem::ModelMemory::instance();
    auto answer = [](const modelmem::Decision &d) {
        tools::ModelDecision out;
        out.allowed = d.allowed;
        out.reason = d.reason;
        return out;
    };
    if (!QCoreApplication::instance() || QThread::currentThread() == QCoreApplication::instance()->thread()) {
        const modelmem::Decision d = mm.requestLoad(id, displayName, bytes, where, unloader);
        if (!d.allowed && m_window)
            m_window->showModelMessage(d.reason, 10000);
        return answer(d);
    }
    // 0.100.0 (STF4b): from the tool's work thread: the models that must go are unloaded in the registry's work thread, and this
    // thread (not the window's) waits for their memory before the answer
    const modelmem::Decision d = modelmem::ModelMemory::requestLoadFromWorker(&mm, id, displayName, bytes, where, unloader);
    if (!d.allowed) {
        const QString reason = d.reason;
        QMetaObject::invokeMethod(this, [this, reason] {
            if (m_window)
                m_window->showModelMessage(reason, 10000);
        }, Qt::QueuedConnection);
    }
    return answer(d);
}

void Host::modelLoaded(const QString &id)
{
    onMainThread(this, "modelLoaded", [this, id] {
        modelmem::ModelMemory::instance().modelLoaded(id, [this](const QString &modelId) {
            tools::ToolInterface *t = toolOfModel(modelId);
            tools::ToolModels *m = t ? models(t) : nullptr;
            return m ? m->unloadModel(modelId) : false;
        });
    });
}

void Host::modelUsed(const QString &id)
{
    onMainThread(this, "modelUsed", [id] { modelmem::ModelMemory::instance().modelUsed(id); });
}

void Host::modelUnloaded(const QString &id)
{
    onMainThread(this, "modelUnloaded", [id] { modelmem::ModelMemory::instance().modelUnloaded(id); });
}

void Host::reportDeviceMemory(const QString &where, qint64 total, qint64 available)
{
    onMainThread(this, "reportDeviceMemory", [where, total, available] { modelmem::ModelMemory::instance().reportDeviceMemory(where, total, available); });
}

// the AI engine (1.3): one engine in the process for the program and every tool (core/AiEngine.h); from any thread
const qbai_api *Host::aiEngine(int version)
{
    return ai::Engine::instance().apiFor(version);
}

int Host::aiPickDevice(const QString &choice, qint64 bytes, QString *where)
{
    ai::Engine &e = ai::Engine::instance();
    if (!e.ensureLoaded())
        return -1;
    const ai::Device d = ai::pickDevice(e.devices(true), choice, bytes);
    if (where)
        *where = d.where();
    return d.index;
}

QList<QPair<QString, QString>> Host::aiDeviceChoices()
{
    ai::Engine &e = ai::Engine::instance();
    if (!QCoreApplication::instance() || QThread::currentThread() != QCoreApplication::instance()->thread())
        return ai::deviceChoices(e.devices());
    // 0.100.0 (STF4b): the window's thread never loads the engine or asks it for its devices: the list read in a work thread
    // (Engine::prepare); while that runs, the one entry ("checking", "Checking ...") says to ask again a moment later
    if (e.isLoaded() && e.devicesKnown())
        return ai::deviceChoices(e.knownDevices());
    if (!e.isInstalled() || e.isPrepared())
        return ai::deviceChoices(e.knownDevices());   // no engine (or it could not be loaded): none, as before
    e.prepare();
    return {qMakePair(QStringLiteral("checking"), tr("Checking ..."))};
}

QWidget *Host::aiPanel(const QStringList &kinds, QWidget *parent)
{
    // (no kinds: the engine's own line alone, for a tool that keeps its models itself)
    if (kinds.isEmpty())
        return new AiEngineBar(ai::aiEngineId(), parent);
    return new AiInstallPanel(ai::aiEngineId(), kinds, parent);
}

QString Host::aiModelFile(const QString &modelId, const QString &role) const
{
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(modelId);
    return m ? ai::modelFile(*m, role) : QString();
}

void Host::showAiModels(const QStringList &kinds, const QString &select)
{
    AiModelWindow::open(kinds, m_window, select);
}

// ---- 1.5 (item 170)

void Host::notifyEditorChanged()
{
    if (m_editorPending)
        return;
    m_editorPending = true;
    // queued: the editor has its new size and place when the tools ask (a burst of changes is one signal)
    QTimer::singleShot(0, this, [this] {
        m_editorPending = false;
        emit editorChanged();
    });
}

QString Host::projectDataPath(const QString &toolId, const QString &name)
{
    if (toolId.size() > 40 || name.size() > 40 || !pathsafety::isSafeId(toolId) || !pathsafety::isSafeId(name))
        return QString();
    return QStringLiteral("tooldata/%1/%2.json").arg(toolId, name);
}

namespace {
constexpr qint64 kMaxToolData = 256 * 1024;
}

QStringList Host::projectDataNames(const QString &toolId) const
{
    Project *p = m_window ? m_window->project() : nullptr;
    if (!p || projectDataPath(toolId, QStringLiteral("x")).isEmpty())
        return {};
    QStringList out;
    const QDir d(p->folderPath() + QLatin1String("/tooldata/") + toolId);
    for (const QString &f : d.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
        const QString name = f.chopped(5);
        if (!projectDataPath(toolId, name).isEmpty())
            out << name;
    }
    return out;
}

QByteArray Host::projectData(const QString &toolId, const QString &name) const
{
    Project *p = m_window ? m_window->project() : nullptr;
    const QString rel = projectDataPath(toolId, name);
    if (!p || rel.isEmpty())
        return {};
    const QString path = p->folderPath() + QLatin1Char('/') + rel;
    const QFileInfo fi(path);
    // (an encrypted file is a little larger than its text)
    if (!fi.isFile() || fi.isSymLink() || fi.size() > 2 * kMaxToolData)
        return {};
    QByteArray data;
    if (!vault::readFile(path, &data) || data.size() > kMaxToolData)
        return {};
    return data;
}

bool Host::setProjectData(const QString &toolId, const QString &name, const QByteArray &json, QString *error)
{
    Project *p = m_window ? m_window->project() : nullptr;
    const QString rel = projectDataPath(toolId, name);
    auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (!p)
        return fail(tr("No project is open."));
    if (rel.isEmpty())
        return fail(tr("\"%1\" is no name for a tool's data.").arg(name));
    if (json.size() > kMaxToolData)
        return fail(tr("The data is larger than 256 KiB."));
    const QString path = p->folderPath() + QLatin1Char('/') + rel;
    if (json.isEmpty()) {
        if (!QFileInfo::exists(path) || safesave::removeFile(path))
            return true;
        return fail(tr("%1 could not be removed.").arg(QDir::toNativeSeparators(path)));
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    return safesave::writeFile(path, json, error);
}

tools::EditorView Host::editorView() const
{
    return m_window ? m_window->toolEditorView() : tools::EditorView();
}

void Host::addEditorButton(const QString &commandKey)
{
    if (m_editorButtons.contains(commandKey) || !toolFor(commandKey))
        return;
    m_editorButtons << commandKey;
    if (m_window)
        m_window->placeEditorButtons();
}

tools::ToolModels *Host::models(tools::ToolInterface *tool)
{
    auto *obj = dynamic_cast<QObject *>(tool);
    return obj ? qobject_cast<tools::ToolModels *>(obj) : nullptr;
}

tools::ToolLicenses *Host::licenses(tools::ToolInterface *tool)
{
    auto *obj = dynamic_cast<QObject *>(tool);
    return obj ? qobject_cast<tools::ToolLicenses *>(obj) : nullptr;
}

tools::ToolExtension *Host::extension(tools::ToolInterface *tool)
{
    // the plugin object answers for the interfaces it declares (Q_INTERFACES); a tool built
    // for 1.0 does not know this one
    auto *obj = dynamic_cast<QObject *>(tool);
    return obj ? qobject_cast<tools::ToolExtension *>(obj) : nullptr;
}

// ------------------------------------------------------------------ instance link

QString Host::linkDir()
{
    // Windows' "runtime" folder is the user's home: the per-user temporary folder instead (W2)
    const QString base;
    QString dir;
    if (!base.isEmpty() && QFileInfo(base).isWritable())
        dir = base + QLatin1String("/" QB_APP_ID);
    else
        dir = QDir::tempPath() + QStringLiteral("/" QB_APP_ID); // the temp folder is per user on Windows
    if (!QFileInfo::exists(dir)) {
        QDir().mkpath(dir);
        QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    // Windows 0.106.0 (item 312, found by X-04's Windows form): the folder may have been made before by another account, be a
    // junction to another folder, or be open to others; as on Linux since 0.64.1, the link then goes to a folder of the program's
    // own data folder (portable: inside the program's folder), "link"
    if (!linkDirSafe(dir)) {
        const QString own = qb::dataDir() + QStringLiteral("/link");
        QDir().mkpath(own);
        dir = linkDirSafe(own) ? own : QString();
    }
    return dir;
}

bool Host::linkDirSafe(const QString &dir, bool forceInheritance)
{
    // Windows 0.106.0 (item 312): a real folder (no junction or other reparse point), made by this user (its owner this user or the
    // owner the user's token gives what it makes), and closed to others: an access list that lets in another account is replaced by
    // one for this user and SYSTEM alone
    if (dir.isEmpty())
        return false;
    const std::wstring path = QDir::toNativeSeparators(dir).toStdWString();
    const DWORD attr = GetFileAttributesW(path.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY) || (attr & FILE_ATTRIBUTE_REPARSE_POINT))
        return false;
    PSID owner = nullptr;
    PACL dacl = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, &owner, nullptr, &dacl,
                              nullptr, &sd) != ERROR_SUCCESS)
        return false;
    const QByteArray user = tokenSid(TokenUser), made = tokenSid(TokenOwner);
    const bool ours = sameSid(owner, user) || sameSid(owner, made);
    bool others = !dacl;   // (no access list at all: open to everyone)
    for (DWORD i = 0; dacl && i < dacl->AceCount; ++i) {
        void *ace = nullptr;
        if (!GetAce(dacl, i, &ace) || static_cast<ACE_HEADER *>(ace)->AceType != ACCESS_ALLOWED_ACE_TYPE)
            continue;
        PSID sid = reinterpret_cast<PSID>(&static_cast<ACCESS_ALLOWED_ACE *>(ace)->SidStart);
        if (!sameSid(sid, user) && !sameSid(sid, made) && !wellKnown(sid, WinLocalSystemSid) && !wellKnown(sid, WinBuiltinAdministratorsSid)
            && !wellKnown(sid, WinCreatorOwnerSid))
            others = true;
    }
    LocalFree(sd);
    if (!ours)
        return false;
    return (!forceInheritance && !others) || closeToUser(path, user);
}

QString Host::linkPath() const
{
    const QString dir = linkDir();
    return dir.isEmpty() ? QString() : dir + QStringLiteral("/%1.sock").arg(QCoreApplication::applicationPid());
}

bool Host::startLink()
{
    if (m_server)
        return m_server->isListening();
    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    const QString path = linkPath();
    if (path.isEmpty())
        return false;
    QLocalServer::removeServer(path);
    if (!m_server->listen(path))
        return false;
    // Windows: the server is a named pipe, which leaves no file in the folder; a marker file
    // with the same name lets peers() find this instance (port, W2)
    {
        QFile marker(path);
        if (marker.open(QIODevice::WriteOnly))
            marker.write(m_server->fullServerName().toUtf8() + '\n');
    }
    connect(qApp, &QCoreApplication::aboutToQuit, this, [path] { QFile::remove(path); });
    connect(m_server, &QLocalServer::newConnection, this, [this] {
        if (qEnvironmentVariableIsSet("QB_DEBUG_LINK"))
            std::fprintf(stderr, "link: new connection\n");
        while (QLocalSocket *s = m_server->nextPendingConnection()) {
            connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
            auto serve = [this, s] {
                if (qEnvironmentVariableIsSet("QB_DEBUG_LINK"))
                    std::fprintf(stderr, "link: data %d line %d\n", int(s->bytesAvailable()), int(s->canReadLine()));
                if (s->property("qbAnswered").toBool())
                    return;
                // 0.93.0: a request is one line of at most 64 KiB (the real ones are a few hundred bytes); a longer
                // one is refused, and the rest of it is not kept
                constexpr qint64 kMaxRequest = 64 * 1024;
                auto refuse = [s] {
                    s->setProperty("qbAnswered", true);
                    const QJsonObject r{{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("request too long")}};
                    s->write(QJsonDocument(r).toJson(QJsonDocument::Compact) + '\n');
                    s->flush();
                    s->disconnectFromServer();
                };
                if (!s->canReadLine()) {
                    if (s->bytesAvailable() > kMaxRequest)
                        refuse();
                    return;
                }
                const QByteArray line = s->readLine(kMaxRequest + 2); // the request, and its end of line
                if (!line.endsWith('\n') || line.size() > kMaxRequest + 1) {
                    refuse();
                    return;
                }
                s->setProperty("qbAnswered", true);
                const QJsonObject req = QJsonDocument::fromJson(line).object();
                const QJsonObject reply = handle(req);
                s->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
                s->flush();
            };
            connect(s, &QLocalSocket::readyRead, this, serve);
            // the request may be here already (read while the connection was accepted)
            QTimer::singleShot(0, s, serve);
        }
    });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [path] { QLocalServer::removeServer(path); });
    return true;
}

QStringList Host::peers() const
{
    QStringList out;
    const QString own = linkPath();
    if (own.isEmpty())
        return out;
    QDir d(linkDir());
    for (const QFileInfo &fi : d.entryInfoList({QStringLiteral("*.sock")}, QDir::System | QDir::Files)) {
        const QString path = fi.absoluteFilePath();
        if (path == own)
            continue;
        const qint64 pid = fi.completeBaseName().toLongLong();
        const bool gone = !platform::processAlive(pid); // Windows: the marker file of a named pipe
        if (gone) {
            QFile::remove(path); // left behind by a process that ended without cleaning up
            continue;
        }
        out << path;
    }
    return out;
}

QJsonObject Host::query(const QString &socket, const QJsonObject &request, int timeoutMs)
{
    QLocalSocket s;
    s.connectToServer(socket);
    if (!s.waitForConnected(qMin(timeoutMs, 1500)))
        return {};
    s.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    if (!s.waitForBytesWritten(timeoutMs))
        return {};
    QByteArray line;
    QElapsedTimer t;
    t.start();
    while (!line.endsWith('\n')) {
        if (!s.bytesAvailable() && !s.waitForReadyRead(qMax(1, timeoutMs - int(t.elapsed()))))
            break;
        line += s.readAll();
    }
    s.disconnectFromServer();
    return QJsonDocument::fromJson(line).object();
}

QJsonObject Host::handle(const QJsonObject &req)
{
    const QString cmd = req.value(QStringLiteral("cmd")).toString();
    if (cmd == QLatin1String("info")) {
        QJsonObject o;
        if (m_window && m_window->project())
            o = m_window->toolProjectInfo();
        o.insert(QStringLiteral("pid"), QCoreApplication::applicationPid());
        o.insert(QStringLiteral("standalone"), m_standalone);
        o.insert(QStringLiteral("version"), QStringLiteral(QB_APP_VERSION));
        return o;
    }
    if (cmd == QLatin1String("send")) {
        QString error;
        bool ok = false;
        if (!m_window || !m_window->project())
            error = tr("That window has no project open any more.");
        else
            ok = m_window->receiveFromTool(sendRequestFromJson(req.value(QStringLiteral("request")).toObject()), &error);
        return QJsonObject{{QStringLiteral("ok"), ok}, {QStringLiteral("error"), error}};
    }
    if (cmd == QLatin1String("showProject")) {   // 0.64.2: a second start with a project open here
        const bool ok = m_window && m_window->showIfOpen(req.value(QStringLiteral("path")).toString());
        return QJsonObject{{QStringLiteral("ok"), ok}};
    }
    if (cmd == QLatin1String("run")) {
        const QString key = req.value(QStringLiteral("key")).toString();
        return QJsonObject{{QStringLiteral("ok"), runCommand(key)}};
    }
    if (cmd == QLatin1String("joinLink") && m_standalone.isEmpty() && m_window) { // 1.0 (card N4): a link opened by a second start
        const QString link = req.value(QStringLiteral("link")).toString();
        if (!collab::isJoinLink(link))
            return QJsonObject{{QStringLiteral("ok"), false}};
        QMetaObject::invokeMethod(this, [link] { joinlink::open(link); }, Qt::QueuedConnection);
        return QJsonObject{{QStringLiteral("ok"), true}};
    }
    return QJsonObject{{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unknown request")}};
}

QJsonObject toJson(const tools::SendRequest &r)
{
    return QJsonObject{{QStringLiteral("file"), r.file},
                       {QStringLiteral("title"), r.title},
                       {QStringLiteral("mode"), r.mode},
                       {QStringLiteral("targetId"), r.targetId}};
}

tools::SendRequest sendRequestFromJson(const QJsonObject &o)
{
    tools::SendRequest r;
    r.file = o.value(QStringLiteral("file")).toString();
    r.title = o.value(QStringLiteral("title")).toString();
    r.mode = o.value(QStringLiteral("mode")).toString();
    r.targetId = o.value(QStringLiteral("targetId")).toString();
    return r;
}

} // namespace toolhost
} // namespace qb
