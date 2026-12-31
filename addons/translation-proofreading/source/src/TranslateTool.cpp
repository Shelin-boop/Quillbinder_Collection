#include "TranslateTool.h"

#include "LanguageEngine.h"
#include "OptionsPage.h"
#include "Panel.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QLocale>
#include <QSettings>
#include <QTranslator>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QMenu>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <QVBoxLayout>
#include <QWidget>

// (the add-on's TP_VERSION, a definition of the build, is also the name of a type in Windows' winnt.h)
#pragma push_macro("TP_VERSION")
#undef TP_VERSION
#include <windows.h>
#pragma pop_macro("TP_VERSION")

using namespace qb::tools;

namespace tp {

const QString TranslateTool::kWindow = QStringLiteral("translation-proofreading.window");
const QString TranslateTool::kInspector = QStringLiteral("translation-proofreading.inspector");
const QString TranslateTool::kTab = QStringLiteral("translation-proofreading.panel");

namespace {

const char *kVersion = TP_VERSION;

// The add-on's own window: the panel side by side. It remembers its size and place.
class ToolWindow : public QWidget
{
public:
    ToolWindow(TranslateTool *tool, QWidget *parent)
        : QWidget(parent, Qt::Window)
        , m_tool(tool)
    {
        setObjectName(QStringLiteral("tpWindow"));
        setWindowTitle(tool->name());
        if (QFileInfo::exists(tool->iconPath()))
            setWindowIcon(QIcon(tool->iconPath()));
        m_panel = new Panel(tool, Panel::Place::Window, this);
        auto *l = new QVBoxLayout(this);
        l->setContentsMargins(0, 0, 0, 0);
        l->addWidget(m_panel);
        if (!restoreGeometry(tool->setting(QStringLiteral("windowGeometry")).toByteArray()))
            resize(1000, 560);
    }
    Panel *panel() const { return m_panel; }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        m_tool->setSetting(QStringLiteral("windowGeometry"), saveGeometry());
        QWidget::closeEvent(e);
    }
    void hideEvent(QHideEvent *e) override
    {
        QWidget::hideEvent(e);
        QMetaObject::invokeMethod(m_tool, [t = m_tool] { t->updateCommandState(); }, Qt::QueuedConnection);
    }

private:
    TranslateTool *m_tool;
    Panel *m_panel;
};

} // namespace

// 1.6: with a program that has tool interface 1.3, the engine is used through this: every load asks the program first
// (ToolHost::requestModelLoad) and reports loaded, used and unloaded models to its registry, with the message "Model change
// in progress" around a change. A model keeps one entry in the registry, however many slots hold it (a chat model does both
// tasks; two steps may use one model).
class RegisteredEngine : public EngineInterface
{
public:
    RegisteredEngine(ToolHost *host, ModelStore *store, EngineInterface *raw)
        : m_host(host)
        , m_store(store)
        , m_raw(raw)
    {
    }

    bool load(const QString &slot, const ModelFiles &model, int threads, QString *error) override
    {
        if (m_closing) {
            if (error)
                *error = TranslateTool::tr("The program is closing.");
            return false;
        }
        Busy busy(this);
        {
            QMutexLocker l(&m_mutex);
            m_last.insert(slot, qMakePair(model, threads));   // (STF4c) to load it again when the program freed it before a run
        }
        const QString current = m_raw->loaded(slot);
        // 2.1: the model of the writer's own translation server takes no memory here: the program's list has nothing of it, and the
        // slot's model of this computer is let go
        if (model.type == QLatin1String("server")) {
            if (!current.isEmpty() && current != model.id) {
                message(true);
                m_raw->unload(slot);
                forget(current, slot);
                message(false);
            }
            return m_raw->load(slot, model, threads, error);
        }
        bool tracked;
        {
            QMutexLocker l(&m_mutex);
            tracked = m_slots.value(slot) == model.id;
        }
        if (current == model.id && tracked) {
            hostUsed(model.id);
            return m_raw->load(slot, model, threads, error);
        }
        message(true);
        bool ok = true;
        // (TRANSLATION-2) the model that is in the slot goes first, as the engine does it: the program counts the memory it holds
        // when it decides about the new one, and must not ask this tool to unload it while this very job is running
        if (!current.isEmpty() && current != model.id) {
            m_raw->unload(slot);
            forget(current, slot);
        }
        if (!heldElsewhere(model.id, slot)) {
            const CatalogModel *c = m_store->model(model.id);
            const qint64 bytes = c ? qint64(c->memoryMB) * 1024 * 1024 : 0;
            const QString name = c ? c->title : model.id;
            ModelDecision d;
            if (m_closing) {
                d.allowed = false;
                d.reason = TranslateTool::tr("The program is closing.");
            } else {
                d = m_host->requestModelLoad(TranslateTool::registryId(model.id), name, bytes, QStringLiteral("ram"));
            }
            if (!d.allowed) {
                if (error)
                    *error = d.reason;
                ok = false;
            }
        }
        if (ok) {
            // the engine frees the model of the slot first
            ok = m_raw->load(slot, model, threads, error);
            if (m_raw->loaded(slot) != current)
                forget(current, slot);
            {
                QMutexLocker l(&m_mutex);
                if (ok)
                    m_slots.insert(slot, model.id);
                else
                    m_slots.remove(slot);
            }
            if (ok)
                hostLoaded(model.id);
            else if (!heldElsewhere(model.id, slot))
                hostUnloaded(model.id);
        }
        message(false);
        return ok;
    }
    void unload(const QString &slot) override
    {
        {
            QMutexLocker l(&m_mutex);
            m_last.remove(slot);   // (STF4c) unloaded on purpose: a run does not load it again
        }
        const QString current = m_raw->loaded(slot);
        if (current.isEmpty())
            return;
        message(true);
        m_raw->unload(slot);
        forget(current, slot);
        message(false);
    }
    QString loaded(const QString &slot) const override { return m_raw->loaded(slot); }
    QStringList run(const QString &slot, const QStringList &texts, const RunOptions &options,
                    const std::function<bool(int, int)> &progress, QString *error) override
    {
        Busy busy(this);
        if (!reloadIfFreed(slot, error))
            return {};
        use(slot);
        return m_raw->run(slot, texts, options,
                          [this, slot, &progress](int done, int total) {
                              use(slot);
                              return progress ? progress(done, total) : true;
                          },
                          error);
    }
    QList<Alternative> alternatives(const QString &slot, const QString &source, const QString &current, int wordIndex,
                                    const RunOptions &options, int count, QString *error) override
    {
        Busy busy(this);
        if (!reloadIfFreed(slot, error))
            return {};
        use(slot);
        return m_raw->alternatives(slot, source, current, wordIndex, options, count, error);
    }
    QStringList variants(const QString &slot, const QString &text, const RunOptions &options, int count, QString *error) override
    {
        Busy busy(this);
        if (!reloadIfFreed(slot, error))
            return {};
        use(slot);
        return m_raw->variants(slot, text, options, count, error);
    }
    QString version() const override { return m_raw->version(); }

    // The program asks to unload the model `id` (ToolModels::unloadModel): every slot that holds it. The program takes it
    // off its list itself.
    void unloadAll(const QString &id)
    {
        QStringList heldSlots;
        {
            QMutexLocker l(&m_mutex);
            for (auto it = m_slots.begin(); it != m_slots.end(); ++it)
                if (it.value() == id)
                    heldSlots << it.key();
            for (const QString &s : heldSlots)
                m_slots.remove(s);
        }
        if (heldSlots.isEmpty())
            return;
        message(true);
        for (const QString &s : heldSlots)
            m_raw->unload(s);
        message(false);
    }
    bool holds(const QString &id) const
    {
        QMutexLocker l(&m_mutex);
        for (auto it = m_slots.begin(); it != m_slots.end(); ++it)
            if (it.value() == id)
                return true;
        return false;
    }
    // (TRANSLATION-2) a run, a load or a search for other words is in the engine now, and the model `id` is one of the models in
    // the slots: it cannot be unloaded now. Work that uses no model (a dictionary, the warm-up) does not count.
    bool inUse(const QString &id) const { return m_active.load() > 0 && holds(id); }
    // (TRANSLATION-1) the program closes: nothing is asked of the program from now on (a call into the program's thread would wait for
    // that thread, which waits for this one)
    void close() { m_closing = true; }
    // (STF4c) the program's rule freed the slot's model in its work thread after the job loaded it and before this run (that unload
    // had begun before the job's load said it was used): loaded again once. A run holds Busy, so no later unload takes it now.
    bool reloadIfFreed(const QString &slot, QString *error)
    {
        QPair<ModelFiles, int> last;
        {
            QMutexLocker l(&m_mutex);
            if (!m_last.contains(slot))
                return true;
            last = m_last.value(slot);
        }
        if (!m_raw->loaded(slot).isEmpty())
            return true;
        return load(slot, last.first, last.second, error);
    }

private:
    // 2.0 (item 144): the model of the slot as this wrapper loaded it. It must not ask the engine (`m_raw->loaded`): the
    // progress function of a run calls this, and an engine that holds its lock during a run (the engine of 1.6 did)
    // would make the work thread wait for itself.
    void use(const QString &slot)
    {
        QString id;
        {
            QMutexLocker l(&m_mutex);
            id = m_slots.value(slot);
        }
        if (!id.isEmpty())
            hostUsed(id);
    }
    // the calls into the program (they wait for its thread: BlockingQueuedConnection), never after close()
    void message(bool on)
    {
        if (!m_closing)
            m_host->modelMessage(on);
    }
    void hostUsed(const QString &id)
    {
        if (!m_closing)
            m_host->modelUsed(TranslateTool::registryId(id));
    }
    void hostLoaded(const QString &id)
    {
        if (!m_closing)
            m_host->modelLoaded(TranslateTool::registryId(id));
    }
    void hostUnloaded(const QString &id)
    {
        if (!m_closing)
            m_host->modelUnloaded(TranslateTool::registryId(id));
    }
    struct Busy {
        explicit Busy(RegisteredEngine *e) : engine(e) { ++engine->m_active; }
        ~Busy() { --engine->m_active; }
        RegisteredEngine *engine;
    };
    bool heldElsewhere(const QString &id, const QString &exceptSlot) const
    {
        QMutexLocker l(&m_mutex);
        for (auto it = m_slots.begin(); it != m_slots.end(); ++it)
            if (it.key() != exceptSlot && it.value() == id)
                return true;
        return false;
    }
    // the slot no longer holds `id`: when no slot does, the registry loses the model (the program is told)
    void forget(const QString &id, const QString &slot)
    {
        if (id.isEmpty())
            return;
        {
            QMutexLocker l(&m_mutex);
            if (m_slots.value(slot) == id)
                m_slots.remove(slot);
        }
        if (!heldElsewhere(id, slot) && m_raw->loaded(slot) != id)
            hostUnloaded(id);
    }

    ToolHost *m_host;
    ModelStore *m_store;
    EngineInterface *m_raw;
    mutable QMutex m_mutex;
    QHash<QString, QString> m_slots;   // slot -> model id, as this wrapper loaded them
    QHash<QString, QPair<ModelFiles, int>> m_last;   // (STF4c) slot -> the model and threads of its last load
    std::atomic_int m_active{0};       // engine calls that use a model now
    std::atomic_bool m_closing{false};
};

TranslateTool::TranslateTool()
{
    // 1.5: the add-on's own texts in the program's language (before the commands are asked for their texts)
    installTranslations();
    // the models are freed after a while without work (1.4: 15 minutes at first, the writer's setting "unloadMinutes";
    // before 10 minutes), because they take memory
    m_unloadTimer.setSingleShot(true);
    connect(&m_unloadTimer, &QTimer::timeout, this, [this] {
        if (!m_engine)
            return;
        if (m_jobs.busy()) {
            m_unloadTimer.start();
            return;
        }
        bool any = false;
        if (!m_engine->loaded(QStringLiteral("main")).isEmpty()) {
            m_engine->unload(QStringLiteral("main"));
            any = true;
        }
        // the program shows this under the binder for 5 seconds (tool interface 1.2: ToolHost::showMessage; a program
        // with 1.1 has no such call, there the signal only says it)
        if (any) {
            if (m_host && m_host->apiVersion() >= 120)
                m_host->showMessage(unloadMessage(), 5000);
            emit modelsUnloaded(unloadMessage(), 5000);
        }
    });
    connect(this, &TranslateTool::settingsChangedSignal, this, &TranslateTool::updateCommandState);
    // 2.2: what the program's list of all AI models hears of the store
    connect(&m_store, &ModelStore::progress, this, [this](const QString &id, qint64 done, qint64 total) {
        emit progress(id, done, total);
    });
    connect(&m_store, &ModelStore::finished, this, [this](const QString &id, bool ok, const QString &message) {
        emit finished(id, ok, message);
    });
    connect(&m_store, &ModelStore::changed, this, &TranslateTool::changed);
}

TranslateTool::~TranslateTool()
{
    // (TRANSLATION-1) a job that is still in a model load uses the engine and the store: they stay until it has ended. Nothing is
    // asked of the program from now on; the wait is the load's own time (it cannot be interrupted). A worker that has not ended
    // after that keeps its objects (they are not deleted: a leak at exit is better than a crash).
    if (m_registered)
        m_registered->close();
    m_lookups.shutdown(0);
    const bool ended = m_jobs.shutdown(60000);
    if (ended)
        delete m_registered;
    m_registered = nullptr;
    if (m_translator && QCoreApplication::instance())
        QCoreApplication::removeTranslator(m_translator);
}

// 1.5: the tool interface does not tell the add-on the program's language (ToolHost has no such call), so it reads what the
// program reads: QB_LANGUAGE, then the setting "app/language" in the program's own settings (the add-on runs in the program's
// process), then the system's language. The texts are in tp_<code>.qm, compiled into the add-on (resources/translations);
// English is the source text, and a language the add-on has no file for stays English.
void TranslateTool::installTranslations()
{
    QString setting;
    if (!QCoreApplication::organizationName().isEmpty() || !QCoreApplication::applicationName().isEmpty()) {
        const QSettings s;
        setting = s.value(QStringLiteral("app/language")).toString();
    }
    m_language = languageFromSettings(qEnvironmentVariable("QB_LANGUAGE"), setting, QLocale::system().name());
    if (m_language == QLatin1String("en"))
        return;
    auto *t = new QTranslator(this);
    if (t->load(QStringLiteral(":/translation-proofreading/translations/tp_%1.qm").arg(m_language))) {
        QCoreApplication::installTranslator(t);
        m_translator = t;
    } else {
        delete t;
    }
}

QString TranslateTool::version() const
{
    return QString::fromLatin1(kVersion);
}

QList<Command> TranslateTool::commands() const
{
    // 2.0: one command, as before its key ".window": the menu entry and the toolbar button open the inspector tab (the
    // separate window is opened from the button in the panel)
    Command window;
    window.key = kWindow;
    window.text = tr("&Translation Helper...");
    window.place = QStringLiteral("edit/writing-tools");
    window.icon = QStringLiteral("applications-education-language");
    window.toolTip = tr("Suggestions for translating between English and German and for proofreading, in the inspector");
    return {window};
}

void TranslateTool::setHost(ToolHost *host)
{
    m_host = host;
    if (!m_host)
        return;
    m_store.setDataDir(m_host->dataDir(id()));
    m_store.setPluginDir(addonDir() + QStringLiteral("/qtplugins"));
    connect(&m_store, &ModelStore::changed, this, [this] {
        for (const QPointer<Panel> &p : m_panels)
            if (p)
                p->reloadSettings();
    });
    if (QObject *ev = m_host->events())
        connect(ev, SIGNAL(settingsChanged()), this, SIGNAL(settingsChangedSignal()));
    if (QObject *ev = m_host->events(); ev && hostHasServer())   // (another server, or it has another model now)
        connect(ev, SIGNAL(translationServerChanged()), this, SLOT(showServerState()));
    migrateSettings();
    // the add-on's own icon on the menu entries and the toolbar button (tool interface 1.1); the actions exist
    // once the main window is built
    QTimer::singleShot(0, this, &TranslateTool::updateCommandState);
}

void TranslateTool::updateCommandState()
{
    if (!m_host || m_host->apiVersion() < 110)
        return;
    const QString icon = QFileInfo::exists(iconPath()) ? iconPath() : QString();
    m_host->setCommandState(kWindow, m_window && m_window->isVisible(), icon, QString());
    m_host->setCommandState(kInspector, false, icon, QString());
}

QString TranslateTool::addonDir() const
{
    const QString env = qEnvironmentVariable("QB_TP_DIR");
    if (!env.isEmpty())
        return env;
    return m_host ? m_host->contentDirs(QStringLiteral("translation-proofreading")).value(0) : QString();
}

QString TranslateTool::iconPath() const
{
    const QString dir = addonDir();
    return dir.isEmpty() ? QStringLiteral("applications-education-language") : dir + QStringLiteral("/icons/translation-proofreading.svg");
}

void TranslateTool::run(const QString &commandKey)
{
    if (commandKey == kWindow || commandKey == kInspector) {
        if (m_host && m_host->apiVersion() >= 110) {
            m_host->showInspectorTab(kTab);
            updateCommandState();
        } else {
            openWindow();   // a program without inspector tabs for tools
        }
    }
}

void TranslateTool::openWindow(Panel *from)
{
    if (!m_window) {
        auto *w = new ToolWindow(this, m_host ? m_host->window() : nullptr);
        w->setAttribute(Qt::WA_DeleteOnClose, false);
        m_panels << w->panel();
        m_window = w;
    }
    if (from)
        windowPanel()->takeOver(from);
    m_window->show();
    m_window->raise();
    m_window->activateWindow();
    updateCommandState();
}

Panel *TranslateTool::windowPanel() const
{
    return m_window ? m_window->findChild<Panel *>() : nullptr;
}

Panel *TranslateTool::inspectorPanel() const
{
    for (const QPointer<Panel> &p : m_panels)
        if (p && p->place() == Panel::Place::Inspector)
            return p;
    return nullptr;
}

void TranslateTool::showInspector(Panel *from)
{
    if (m_host && m_host->apiVersion() >= 110)
        m_host->showInspectorTab(kTab);
    if (Panel *p = inspectorPanel(); p && from)
        p->takeOver(from);
    if (m_window)
        m_window->hide();
    updateCommandState();
}

void TranslateTool::panelSettingsChanged(Panel *from)
{
    for (const QPointer<Panel> &p : m_panels)
        if (p && p != from)
            p->reloadSettingsQuietly();
}

void TranslateTool::warmUp()
{
    if (m_warmed)
        return;
    m_warmed = true;
    m_jobs.submit([](const CancelFlag &) { ensureEnglishData(); }, QStringLiteral("warm-up"));
}

QString TranslateTool::optionsPage() const
{
    return m_host && m_host->apiVersion() >= 110 ? QStringLiteral("Section") : QStringLiteral("General");
}

OptionsSection *TranslateTool::createOptions(QWidget *parent)
{
    return m_host ? new OptionsPage(this, parent) : nullptr;
}

void TranslateTool::shutdown()
{
    // (TRANSLATION-1) nothing is asked of the program any more, the lookups end by themselves, and the wait for the worker lets the
    // program's thread answer what the worker still asks: the close is as short as the step the worker is in. A model that is
    // loading cannot be interrupted: the writer is told what the program waits for.
    if (m_registered)
        m_registered->close();
    m_lookups.shutdown(0);
    if (!m_jobs.shutdown(1000)) {
        if (m_host && m_host->apiVersion() >= 120)
            m_host->showMessage(tr("Waiting for the model to finish loading..."), 5000);
        m_jobs.shutdown(60000);
    }
    if (m_window) {
        setSetting(QStringLiteral("windowGeometry"), m_window->saveGeometry());
        m_window->close();
    }
}

int TranslateTool::openWindows() const
{
    return m_window && m_window->isVisible() ? 1 : 0;
}

QList<InspectorTab> TranslateTool::inspectorTabs() const
{
    return {InspectorTab{kTab, iconPath(), tr("Translation Helper")}};
}

QWidget *TranslateTool::createInspectorTab(const QString &key, QWidget *parent)
{
    if (key != kTab)
        return nullptr;
    auto *p = new Panel(const_cast<TranslateTool *>(this), Panel::Place::Inspector, parent);
    m_panels << p;
    return p;
}

QList<ToolbarButton> TranslateTool::toolbarButtons() const
{
    return {ToolbarButton{kWindow, QString()}};
}

QMenu *TranslateTool::commandMenu(const QString &commandKey)
{
    if (commandKey != kWindow)
        return nullptr;
    if (!m_menu) {
        m_menu = new QMenu;
        m_menu->setObjectName(QStringLiteral("tpMenu"));
        m_menu->addAction(tr("Open in the Inspector"), this, [this] { run(kWindow); });
        m_menu->addAction(tr("Open in a Separate Window"), this, [this] { openWindow(inspectorPanel()); });
        m_menu->addSeparator();
        m_menu->addAction(tr("Options..."), this, &TranslateTool::showOptions);
    }
    return m_menu;
}

QVariant TranslateTool::setting(const QString &key, const QVariant &def) const
{
    return m_host ? m_host->setting(id(), key, def) : def;
}

void TranslateTool::setSetting(const QString &key, const QVariant &value)
{
    if (m_host)
        m_host->setSetting(id(), key, value);
}

Rules TranslateTool::rules() const
{
    Rules r;
    r.noEmDash = setting(QStringLiteral("noEmDash"), true).toBool();
    r.american = setting(QStringLiteral("american"), true).toBool();
    r.curlyQuotes = setting(QStringLiteral("curlyQuotes"), true).toBool();
    r.plainEllipsis = setting(QStringLiteral("plainEllipsis"), true).toBool();
    r.replacements = parseReplacements(setting(QStringLiteral("replacements")).toString());
    return r;
}

int TranslateTool::threads() const
{
    // 1.6: one setting for every AI function (File > Options > General > AI Models)
    if (hostHasRegistry())
        return qMax(1, m_host->aiThreads());
    const int ideal = qMax(1, QThread::idealThreadCount());
    return qBound(1, setting(QStringLiteral("threads"), qMax(1, ideal - 1)).toInt(), ideal);
}

QString TranslateTool::loadProblem(const QString &slot, const QString &modelId)
{
    // 1.6: with a 1.3 host the program's rule decides (the load asks it and says why it refuses)
    if (hostHasRegistry())
        return QString();
    const CatalogModel *m = m_store.model(modelId);
    if (!m)
        return QString();
    if (m_engine && m_engine->loaded(slot) == modelId)
        return QString();   // loaded already
    // the model in the slot is freed first
    qint64 freed = 0;
    if (m_engine) {
        const QString current = m_engine->loaded(slot);
        if (!current.isEmpty())
            if (const CatalogModel *c = m_store.model(current))
                freed = c->memoryMB;
    }
    return memoryProblem(*m, Machine::now(), true, freed);
}

void TranslateTool::lowerPriority()
{
    // Windows (2026-11-16): the thread below normal; the threads the engine and OpenMP start begin at normal priority
    // (Windows gives a new thread no priority of the one that starts it), so on Windows only one core left free keeps
    // the program responsive
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
}

QString TranslateTool::standardModel() const
{
    // Hy-MT3 in the size that this computer has the memory for
    const Machine machine = Machine::now();
    for (const QString &id : {QStringLiteral("hy-mt3-7b"), QStringLiteral("hy-mt3-7b-small")}) {
        const CatalogModel *m = m_store.model(id);
        if (m && hostHasRegistry() && roomBesideOthers(*m, machine))
            return id;
    }
    return QStringLiteral("qwen3-1.7b");
}

QString TranslateTool::chosenModel() const
{
    const QString chosen = setting(QStringLiteral("model")).toString();
    if (m_store.model(chosen))
        return chosen;
    // (nothing chosen, and the small Hy-MT3 is there: it stays, the large one is no gain worth a second download)
    const QString smaller = QStringLiteral("hy-mt3-7b-small"), standard = standardModel();
    return standard == QLatin1String("hy-mt3-7b") && !m_store.isInstalled(standard) && m_store.model(smaller) && m_store.isInstalled(smaller) ? smaller : standard;
}

QString TranslateTool::helperModel() const
{
    const QString chosen = chosenModel();
    auto usable = [this](const QString &id) {
        const CatalogModel *m = m_store.model(id);
        return m && m_store.isInstalled(id) && (m->type != QLatin1String("gguf") || languageEngineInstalled());
    };
    if (usable(chosen))
        return chosen;
    // the chosen one is not there: another one that is; the better one first
    for (const QString &id : modelOrder())
        if (usable(id))
            return id;
    // (only its engine is missing, and there is no other one: the work says what to install)
    return m_store.isInstalled(chosen) ? chosen : QString();
}

QString TranslateTool::missingForChosen() const
{
    const CatalogModel *m = m_store.model(chosenModel());
    if (!m)
        return QString();
    const CatalogModel *now = m_store.model(helperModel());
    if (!m_store.isInstalled(m->id))
        return !now ? tr("No model is downloaded yet: download %1 in File > Options > Translation Helper.").arg(m->title)
               : setting(QStringLiteral("model")).toString().isEmpty()
                   ? tr("%1 is the standard model now: it gets the meaning right far more often. Download it (%2 GB) or choose %3 in File > "
                        "Options > Translation Helper. Until then %3 does the work.")
                         .arg(m->title, QString::number(m->sizeMB / 1000.0, 'f', 1), now->title)
                   : tr("%1 is not downloaded yet: File > Options > Translation Helper. Until then %2 does the work.").arg(m->title, now->title);
    if (m->type == QLatin1String("gguf") && !languageEngineInstalled())
        return now && now != m ? tr("%1 needs the AI engine 1.4 or later, a part of Quillbinder: Help > Add-ons and Updates > Add-on Manager > Repair Parts puts it back. Until then %2 does "
                                    "the work.").arg(m->title, now->title)
                               : tr("%1 needs the AI engine 1.4 or later, a part of Quillbinder: Help > Add-ons and Updates > Add-on Manager > Repair Parts puts it back.").arg(m->title);
    return QString();
}

void TranslateTool::setServerOn(bool on)
{
    setSetting(QStringLiteral("server"), on);
    settingsApplied();
}

void TranslateTool::showServerState()
{
    for (const QPointer<Panel> &p : m_panels)
        if (p)
            p->updateNotice();
}

ModelFiles TranslateTool::serverModel() const
{
    const QJsonObject s = server();
    ModelFiles f;
    f.type = QStringLiteral("server");
    f.id = QStringLiteral("server:") + s.value(QStringLiteral("model")).toString();   // (another model there: no kept sentence of the old one)
    f.dir = s.value(QStringLiteral("name")).toString() + QLatin1Char('/') + s.value(QStringLiteral("host")).toString();
    f.prompt = s.value(QStringLiteral("prompt")).toString();
    if (f.prompt.isEmpty())   // (it has not told yet; every model a server offers is asked in this way)
        f.prompt = QStringLiteral("hy-mt");
    return f;
}

QString TranslateTool::serverTitle() const
{
    const QJsonObject s = server();
    const QString name = s.value(QStringLiteral("name")).toString(), model = s.value(QStringLiteral("model")).toString();
    return model.isEmpty() ? name : tr("%1 on %2").arg(model, name);
}

QString TranslateTool::proofreadingModel() const
{
    const QString id = helperModel();
    const CatalogModel *m = m_store.model(id);
    if (!m || m->is(QStringLiteral("corrector")))
        return id;
    for (const QString &other : {QStringLiteral("qwen3-4b"), QStringLiteral("qwen3-1.7b")})
        if (m_store.model(other) && m_store.isInstalled(other))
            return other;
    return QString();
}

bool TranslateTool::languageEngineInstalled() const
{
    if (!hostHasRegistry())
        return false;
    // (contentDirs gives the folders of the packages that are switched on; llama.cpp's library is in the AI engine since 1.4)
    for (const QString &dir : m_host->contentDirs(QStringLiteral("engine")))
        if (!QDir(dir + QStringLiteral("/lib")).entryList({QStringLiteral("*llama*")}, QDir::Files).isEmpty())
            return true;
    return false;
}

QString TranslateTool::dictionaryFile(const QString &lang) const
{
    const QString id = dictionaryIdFor(lang);
    if (!m_store.model(id) || !m_store.isInstalled(id))
        return QString();
    return m_store.filePath(id, lang + QStringLiteral("-dictionary.qz"));
}

QHash<QString, QString> TranslateTool::dictionaries() const
{
    QHash<QString, QString> out;
    for (const Language &l : languages()) {
        if (l.code == QLatin1String("en"))
            continue;
        const QString f = dictionaryFile(l.code);
        if (!f.isEmpty())
            out.insert(l.code, f);
    }
    return out;
}

// ---- the update from 1.6: the settings, and the files of models that are gone

namespace {
const QStringList &removedIds()
{
    static const QStringList ids = [] {
        QStringList l{QStringLiteral("coedit-large"), QStringLiteral("coedit-base"), QStringLiteral("opus-mt-big-de-en")};
        for (const QString &c : {QStringLiteral("de"), QStringLiteral("es"), QStringLiteral("fr"), QStringLiteral("it"),
                                 QStringLiteral("ru"), QStringLiteral("id"), QStringLiteral("nl"), QStringLiteral("pl"),
                                 QStringLiteral("tr"), QStringLiteral("pt")}) {
            l << QStringLiteral("opus-mt-%1-en").arg(c) << QStringLiteral("opus-mt-en-%1").arg(c);
        }
        return l;
    }();
    return ids;
}
qint64 folderSize(const QString &dir)
{
    qint64 n = 0;
    QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        n += it.fileInfo().size();
    }
    return n;
}
} // namespace

QList<TranslateTool::RemovedModel> TranslateTool::removedModels() const
{
    QList<RemovedModel> out;
    for (const QString &id : removedIds()) {
        const QString dir = m_store.modelsDir() + QLatin1Char('/') + id;
        const QFileInfo info(dir);
        if (!info.isDir())
            continue;
        RemovedModel r;
        r.id = id;
        r.dir = dir;
        // (TRANSLATION-10) a link into another folder: it is unlinked, what is behind it is not counted and not touched
        r.isLink = info.isSymLink() || info.isJunction();
        r.bytes = r.isLink ? 0 : folderSize(dir);
        r.title = id.startsWith(QLatin1String("coedit")) ? tr("CoEdIT (%1)").arg(id) : tr("OPUS-MT (%1)").arg(id);
        out << r;
    }
    return out;
}

bool TranslateTool::removeRemovedModels(QString *error)
{
    bool ok = true;
    for (const RemovedModel &r : removedModels()) {
        if (!ModelStore::removeFolder(r.dir)) {
            ok = false;
            if (error)
                *error = tr("Cannot remove %1").arg(QDir::toNativeSeparators(r.dir));
        }
    }
    return ok;
}

QString TranslateTool::licenseText() const
{
    QStringList parts;
    parts << tr("Translation Helper %1").arg(version());
    parts << QString();
    // (the page of File > Options keeps one line; the explanation is here)
    parts << tr("The Translation Helper gives suggestions: it translates between English and German and proofreads text in both, "
                "on this computer. Its translations are not precise; check each one, which needs a working knowledge of "
                "both languages. Download a model once (it is checked, then used without any connection).");
    parts << QString();
    parts << tr("Models");
    for (const CatalogModel &m : m_store.models()) {
        if (m.type == QLatin1String("data"))
            continue;
        parts << QStringLiteral("- %1: %2 (%3)").arg(m.credit, m.license, m.licenseUrl);
    }
    parts << QString();
    parts << tr("Dictionaries");
    parts << tr("- The dictionaries of the other languages are extracts of the Wiktionary (CC BY-SA 4.0, "
                "https://creativecommons.org/licenses/by-sa/4.0/), downloaded separately.");
    parts << tr("- Princeton WordNet 3.0 (meanings, words of a similar meaning and related words; WordNet license): "
                "https://wordnet.princeton.edu/license-and-commercial-use");
    parts << tr("- The American spellings come from SCOWL by Kevin Atkinson.");
    parts << QString();
    parts << tr("Engine");
    parts << QStringLiteral("- CTranslate2 (MIT), oneDNN (Apache-2.0), SentencePiece (Apache-2.0), LLVM OpenMP (Apache-2.0 with LLVM exceptions)");
    parts << tr("- Hy-MT3 runs in the AI engine of the program: llama.cpp and ggml (MIT).");
    return parts.join(QLatin1Char('\n'));
}

void TranslateTool::migrateSettings()
{
    const int version = m_host ? setting(QStringLiteral("settingsVersion"), 0).toInt() : 3;
    if (version >= 3)
        return;
    if (version == 2) {
        // 2.1: 2.0 wrote its default, Qwen3 1.7B, into the settings without being asked: that is no choice, so the standard model
        // of now takes its place (helperModel: a downloaded Qwen3 goes on until the writer downloads the new one; nothing is
        // downloaded by itself). Qwen3 4B was chosen by the writer and stays.
        if (setting(QStringLiteral("model")).toString() == QLatin1String("qwen3-1.7b"))
            setSetting(QStringLiteral("model"), QString());
        setSetting(QStringLiteral("settingsVersion"), 3);
        return;
    }
    // 1.6: one model per task (CoEdIT, OPUS-MT, Qwen); 2.0: Qwen3 1.7B or 4B
    const QString corrector = setting(QStringLiteral("corrector")).toString();
    const QString translator = setting(QStringLiteral("translator")).toString();
    const bool four = corrector == QLatin1String("qwen3-4b") || translator == QLatin1String("qwen3-4b");
    if (!setting(QStringLiteral("model")).isValid())
        setSetting(QStringLiteral("model"), four ? QStringLiteral("qwen3-4b") : QString());   // (2.1: none is the standard one)
    // 1.5: the two language lists (langFrom, langTo) are not carried over (TRANSLATION-13). In 1.6 the task Automatic proofread English
    // text and translated German text, whatever the lists said; in 2.0 a fixed input language turns the detection off, so the first-start
    // pair German to English would make every English text a translation from German. 2.0 starts with the input language
    // "Automatic" and the output language English, which does what Automatic did.
    // the rules, the speed settings and the window's place keep their keys; "live" is gone (the work always follows typing)
    setSetting(QStringLiteral("settingsVersion"), 3);
    m_migrated = true;
}

EngineInterface *TranslateTool::engine(QString *error)
{
    if (m_engine)
        return wrapped();
    auto fail = [&](const QString &e) -> EngineInterface * {
        m_engineError = e;
        if (error)
            *error = e;
        return nullptr;
    };
    if (!m_engineError.isEmpty())
        return fail(m_engineError);
    const QString dir = addonDir();
    // Windows (2026-11-16): qb-tp-engine.dll with MSVC's OpenMP (vcomp140.dll) beside it; the altered search path
    // finds the DLLs an engine needs in its own folder first
    const QString lib = dir + QStringLiteral("/qb-tp-engine.dll");
    if (dir.isEmpty() || !QFileInfo::exists(lib))
        return fail(tr("The engine of the Translation Helper is missing. Help > Add-ons and Updates > Add-on Manager > Repair Parts puts it back."));
    HMODULE h = LoadLibraryExW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(lib).utf16()), nullptr,
                               LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!h)
        return fail(tr("Cannot load the engine: %1").arg(QStringLiteral("Windows error %1").arg(GetLastError())));
    auto create = reinterpret_cast<TpEngineCreateFn>(reinterpret_cast<void *>(GetProcAddress(h, "qb_tp_engine_create")));
    if (!create)
        return fail(tr("The engine is damaged (no entry point)."));
    // 2.1: beside it the program's AI engine, for the models that need it; nothing of it is loaded before such a model is
    m_engine = new EngineChoice(create(), new LanguageEngine([this](QString *why) -> const qbai_api * {
        const qbai_api *api = hostHasRegistry() ? m_host->aiEngine(4) : nullptr;
        if (!api && why)
            *why = tr("This model needs the AI engine 1.4 or later, a part of Quillbinder: Help > Add-ons and Updates > Add-on Manager > Repair Parts puts it back.");
        return api;
    }), new LanguageEngine([this](QString *) -> const qbai_api * { return hostHasServer() ? m_host->translationServerEngine(4) : nullptr; }));
    return wrapped();
}

// 1.6: the engine as the panel uses it: with a 1.3 host through the registry, else itself
EngineInterface *TranslateTool::wrapped()
{
    if (!m_engine || !hostHasRegistry())
        return m_engine;
    if (!m_registered)
        m_registered = new RegisteredEngine(m_host, &m_store, m_engine);
    return m_registered;
}

bool TranslateTool::unloadModel(const QString &id)
{
    // the program's rule (idle too long, memory short) asks; a model a job uses now stays
    // (TRANSLATION-2) only a run, a load or a search for other words that uses a model counts: the warm-up and the lookups of
    // a dictionary use none, and the model the running job is about to replace is not its own to keep
    const QString model = id.section(QLatin1Char(':'), 1);
    if (m_registered && m_registered->inUse(model))
        return false;
    if (m_registered)
        m_registered->unloadAll(model);
    return true;
}

// ---- 2.2: the models in the program's list of all AI models (tool interface 1.8; 2.4: 1.9)

QStringList TranslateTool::modelOrder()
{
    return {QStringLiteral("hy-mt3-7b"), QStringLiteral("hy-mt3-7b-small"), QStringLiteral("qwen3-4b"), QStringLiteral("qwen3-1.7b")};
}

const CatalogModel *TranslateTool::aiModel(const QString &id) const
{
    const CatalogModel *m = m_store.model(id);
    return m && m->type != QLatin1String("data") ? m : nullptr;
}

QList<AiModel> TranslateTool::aiModels() const
{
    QStringList ids;
    for (const QString &id : modelOrder())
        if (aiModel(id))
            ids << id;
    for (const CatalogModel &m : m_store.models())
        if (aiModel(m.id) && !ids.contains(m.id))
            ids << m.id;
    if (!m_host)
        ids.clear();   // (the store has no folder yet)
    QList<AiModel> out;
    for (const QString &id : std::as_const(ids))
        out << described(*m_store.model(id), name());
    return out;
}

QList<AiModel> TranslateTool::aiData() const
{
    QList<AiModel> out;
    if (m_host)
        for (const CatalogModel &m : m_store.models())
            if (!aiModel(m.id))
                out << described(m, tr("Dictionary"));
    return out;
}

AiModel TranslateTool::described(const CatalogModel &m, const QString &function) const
{
    AiModel a;
    a.id = m.id;
    a.title = m.title;
    a.function = function;
    a.summary = QCoreApplication::translate("tp::Catalog", m.summary.toUtf8().constData());
    a.credit = m.credit;
    a.license = m.license;
    a.licenseUrl = m.licenseUrl;
    for (const CatalogFile &f : m.files)
        a.diskBytes += f.size;
    a.memoryBytes = qint64(m.memoryMB) * 1024 * 1024;
    a.installed = m_store.isInstalled(m.id);
    const bool downloading = m_store.busyWith() == m.id;
    a.partial = !a.installed && !downloading && !QDir(m_store.modelsDir() + QLatin1Char('/') + m.id).isEmpty(QDir::Files | QDir::Hidden);
    a.tooLarge = m.memoryMB > 0 ? memoryProblem(m, Machine::now(), false) : QString();
    a.problem = a.installed || downloading ? QString() : m_store.downloadProblem(m.id);
    return a;
}

bool TranslateTool::importAiModel(const QString &id, const QString &folder, QString *why)
{
    if (!m_host || !m_store.model(id)) {
        if (why)
            *why = ModelStore::tr("Unknown model.");
        return false;
    }
    if (m_store.busy()) {
        if (why)
            *why = tr("Another download of the Translation Helper is running.");
        return false;
    }
    return OptionsPage::acceptLicense(this, id, m_host->window()) && m_store.importInBackground(id, folder, why);
}

bool TranslateTool::downloadAiModel(const QString &id, QWidget *parent, QString *why)
{
    QString reason;
    if (!m_host || !m_store.model(id))
        reason = ModelStore::tr("Unknown model.");
    else if (m_store.busy())
        reason = tr("Another download of the Translation Helper is running.");
    else
        reason = m_store.downloadProblem(id);
    if (why)
        *why = reason;
    if (!reason.isEmpty() || !OptionsPage::acceptLicense(this, id, parent))
        return false;
    m_store.download(id);
    return true;
}

QString TranslateTool::downloadingAiModel() const
{
    return m_store.busyWith();
}

void TranslateTool::cancelAiModelDownload()
{
    if (!downloadingAiModel().isEmpty())
        m_store.cancel();
}

bool TranslateTool::removeAiModel(const QString &id, QString *why)
{
    if (m_host && m_store.model(id))
        return m_store.remove(id, why);
    if (why)
        *why = ModelStore::tr("Unknown model.");
    return false;
}

QString TranslateTool::unloadMessage()
{
    return tr("Model unloaded, RAM usage minimal");
}

int TranslateTool::unloadMinutes() const
{
    return qBound(0, setting(QStringLiteral("unloadMinutes"), 15).toInt(), 24 * 60);
}

int TranslateTool::unloadIntervalMs() const
{
#ifdef TP_TEST_SWITCHES
    if (qEnvironmentVariableIsSet("TP_TEST_UNLOAD_MS"))
        return qEnvironmentVariableIntValue("TP_TEST_UNLOAD_MS");
#endif
    return unloadMinutes() * 60 * 1000;
}

void TranslateTool::touchEngine()
{
    // 1.6: with a 1.3 host the program unloads after its own idle time (ToolModels::unloadModel); the own timer is for 1.2
    if (hostHasRegistry()) {
        m_unloadTimer.stop();
        return;
    }
    // 0 minutes: the models stay loaded
    if (unloadIntervalMs() > 0)
        m_unloadTimer.start(unloadIntervalMs());
    else
        m_unloadTimer.stop();
}

void TranslateTool::showOptions()
{
    if (m_host && m_host->apiVersion() >= 110)
        m_host->showOptions(id());
}

void TranslateTool::settingsApplied()
{
    if (m_unloadTimer.isActive())
        touchEngine();   // the new waiting time counts from now
    for (const QPointer<Panel> &p : m_panels)
        if (p)
            p->reloadSettings();
}

} // namespace tp
