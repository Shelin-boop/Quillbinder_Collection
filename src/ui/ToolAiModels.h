#pragma once
// 0.111.0 (issue #104): the AI models that writing tools bring themselves (tools/ToolApi.h, ToolModelStore), for the list in File >
// Options > General > AI Models (ui/AiModelList.h). 0.114.0: also what they download beside them (dictionaries), and the files of a
// model from a folder (ToolModelFiles). The program's own models are in core/AiCatalog.h; the Translation Helper keeps its models itself, with a catalog and downloads of its own.
//
//  - A model's key is "<tool id>:<model id>" ("translation-proofreading:hy-mt3-7b"), as in the program's list of loaded models. No id
//    of the program's catalog has a colon.
//  - A tool that is not loaded, or that the writer has just switched off (it goes with the next start), has no models here.
//  - outdated(): the loaded tools that have models of their own and were built before the interface could name them.
// One download of a tool at a time; the tool's own store does the work, asks its license question and checks the files.
#include "tools/ToolApi.h"

#include <QHash>
#include <QObject>

namespace qb {

class ToolAiModels : public QObject
{
    Q_OBJECT
public:
    static ToolAiModels &instance();

    struct Entry {
        QString key, toolName;
        tools::AiModel model;
        bool data = false;        // no model (a dictionary)
        bool fromFolder = false;  // importFolder() works for it
    };
    QList<Entry> all();
    // false: no tool has this model (now)
    bool find(const QString &key, Entry *entry);

    struct Outdated { QString toolName, version; };
    QList<Outdated> outdated() const;

    // a loaded tool that was not switched off since the start
    static bool inUse(const QString &toolId);
    static bool isKey(const QString &id) { return id.contains(QLatin1Char(':')); }

    QString busyWith() const;     // the key of the model that a tool is downloading ("": none)
    bool busy() const { return !busyWith().isEmpty(); }
    bool download(const QString &key, QWidget *parent, QString *why);
    void cancel(const QString &key);
    bool remove(const QString &key, QString *why);
    bool importFolder(const QString &key, const QString &folder, QString *why);

signals:
    void progress(const QString &key, qint64 done, qint64 total);
    void finished(const QString &key, bool ok, const QString &message);
    void changed();   // a model of a tool was installed or removed, here or on the tool's own page

private slots:
    void toolProgress(const QString &id, qint64 done, qint64 total);
    void toolFinished(const QString &id, bool ok, const QString &message);

private:
    ToolAiModels() = default;
    // the store of a key's tool (null: none)
    tools::ToolModelStore *storeOf(const QString &key) const;
    QString keyOfSender(const QString &id) const;
    QHash<QObject *, QString> m_sources;   // a tool's object with the signals -> the tool's id
};

} // namespace qb
