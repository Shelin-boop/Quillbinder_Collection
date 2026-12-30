#include "ui/ToolAiModels.h"

#include "compile/PluginManager.h"
#include "core/Addons.h"
#include "ui/ToolHost.h"

#include <QSet>

namespace qb {

namespace {
// the loaded tools without those that the Add-on Manager has switched off since the start
QList<tools::ToolInterface *> toolsInUse()
{
    QSet<QString> off;
    for (const addons::Installed &a : addons::installedAddons())
        if (!a.enabled)
            off.insert(a.manifest.id);
    QList<tools::ToolInterface *> out;
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        if (!off.contains(t->id()))
            out << t;
    return out;
}
} // namespace

bool ToolAiModels::inUse(const QString &toolId)
{
    for (tools::ToolInterface *t : toolsInUse())
        if (t->id() == toolId)
            return true;
    return false;
}

ToolAiModels &ToolAiModels::instance()
{
    static ToolAiModels m;
    return m;
}

QList<ToolAiModels::Entry> ToolAiModels::all()
{
    QList<Entry> out;
    for (tools::ToolInterface *t : toolsInUse()) {
        tools::ToolModelStore *store = toolhost::Host::modelStore(t);
        if (!store)
            continue;
        if (QObject *events = store->aiModelEvents(); events && !m_sources.contains(events)) {
            m_sources.insert(events, t->id());
            connect(events, SIGNAL(progress(QString,qint64,qint64)), this, SLOT(toolProgress(QString,qint64,qint64)));
            connect(events, SIGNAL(finished(QString,bool,QString)), this, SLOT(toolFinished(QString,bool,QString)));
            connect(events, SIGNAL(changed()), this, SIGNAL(changed()));
            connect(events, &QObject::destroyed, this, [this](QObject *gone) { m_sources.remove(gone); });
        }
        tools::ToolModelFiles *files = toolhost::Host::modelFiles(t);
        for (const tools::AiModel &m : store->aiModels())
            out << Entry{t->id() + QLatin1Char(':') + m.id, t->name(), m, false, files != nullptr};
        if (files)
            for (const tools::AiModel &m : files->aiData())
                out << Entry{t->id() + QLatin1Char(':') + m.id, t->name(), m, true, true};
    }
    return out;
}

bool ToolAiModels::find(const QString &key, Entry *entry)
{
    if (!isKey(key))
        return false;
    for (const Entry &e : all())
        if (e.key == key) {
            *entry = e;
            return true;
        }
    return false;
}

QList<ToolAiModels::Outdated> ToolAiModels::outdated() const
{
    QList<Outdated> out;
    for (tools::ToolInterface *t : toolsInUse()) {
        // a tool that has licenses of models of its own to show has such models (the Translation Helper since 2.0); its versions
        // before that are known by their id
        const bool ownModels = toolhost::Host::licenses(t) || t->id() == QLatin1String("translation-proofreading");
        if (ownModels && !toolhost::Host::modelStore(t))
            out << Outdated{t->name(), t->version()};
    }
    return out;
}

tools::ToolModelStore *ToolAiModels::storeOf(const QString &key) const
{
    tools::ToolInterface *t = isKey(key) ? toolhost::host().toolOfModel(key) : nullptr;
    return t ? toolhost::Host::modelStore(t) : nullptr;
}

QString ToolAiModels::busyWith() const
{
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        if (tools::ToolModelStore *store = toolhost::Host::modelStore(t))
            if (const QString id = store->downloadingAiModel(); !id.isEmpty())
                return t->id() + QLatin1Char(':') + id;
    return QString();
}

bool ToolAiModels::download(const QString &key, QWidget *parent, QString *why)
{
    all();   // (the signals of the tool are heard from now on)
    tools::ToolModelStore *store = storeOf(key);
    return store && store->downloadAiModel(key.section(QLatin1Char(':'), 1), parent, why);
}

void ToolAiModels::cancel(const QString &key)
{
    if (tools::ToolModelStore *store = storeOf(key))
        store->cancelAiModelDownload();
}

bool ToolAiModels::remove(const QString &key, QString *why)
{
    tools::ToolModelStore *store = storeOf(key);
    return store && store->removeAiModel(key.section(QLatin1Char(':'), 1), why);
}

bool ToolAiModels::importFolder(const QString &key, const QString &folder, QString *why)
{
    all();
    tools::ToolInterface *t = isKey(key) ? toolhost::host().toolOfModel(key) : nullptr;
    tools::ToolModelFiles *files = t ? toolhost::Host::modelFiles(t) : nullptr;
    return files && files->importAiModel(key.section(QLatin1Char(':'), 1), folder, why);
}

QString ToolAiModels::keyOfSender(const QString &id) const
{
    return m_sources.value(sender()) + QLatin1Char(':') + id;
}

void ToolAiModels::toolProgress(const QString &id, qint64 done, qint64 total)
{
    emit progress(keyOfSender(id), done, total);
}

void ToolAiModels::toolFinished(const QString &id, bool ok, const QString &message)
{
    emit finished(keyOfSender(id), ok, message);
}

} // namespace qb
