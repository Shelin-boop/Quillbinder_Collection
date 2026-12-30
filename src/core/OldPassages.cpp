#include "core/OldPassages.h"

#include "core/SafeSave.h"
#include "core/crypto/Vault.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>

#include <algorithm>
#include <iterator>

namespace qb {
namespace oldpassages {

using projectcheck::Finding;
using projectcheck::From;
using projectcheck::Passage;
using projectcheck::What;

namespace {

constexpr qsizetype kMost = 150 * 1000; // bytes of text in one file

// (the words in the file: they stay the same whatever happens to the lists in the code)
constexpr const char *kKinds[] = {"text", "notes", "comment", "title", "synopsis", "object", "mindmap", "names", "tool"};
constexpr const char *kFrom[] = {"snapshot", "kept", "sync", "spare", "livesync", "copy", "backup"};

QString stamp(const QDateTime &t) { return t.toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss")); }
QDateTime timeOf(const QJsonValue &v) { return QDateTime::fromString(v.toString(), QStringLiteral("yyyy-MM-ddTHH:mm:ss")); }

template <size_t N> int numberOf(const char *const (&list)[N], const QString &word, int other)
{
    for (size_t i = 0; i < N; ++i)
        if (word == QLatin1String(list[i]))
            return int(i);
    return other;
}

qsizetype sizeOf(const QString &sentence) { return sentence.toUtf8().size() + 8; }

} // namespace

QString folderName() { return QStringLiteral("tooldata/old-passages"); }

bool isPart(const QString &rel) { return rel.startsWith(folderName() + QLatin1Char('/')) && rel.endsWith(QLatin1String(".json")); }

QString markOf(const QString &compared)
{
    return QString::fromLatin1(QCryptographicHash::hash(compared.toUtf8(), QCryptographicHash::Sha256).toHex().left(24));
}

bool parse(const QByteArray &json, Content *out, QString *why)
{
    QJsonParseError e{};
    const QJsonDocument d = QJsonDocument::fromJson(json, &e);
    if (e.error != QJsonParseError::NoError || !d.isObject()) {
        *why = e.error != QJsonParseError::NoError ? e.errorString() : QCoreApplication::translate("qb::projectcheck", "It is damaged.");
        return false;
    }
    const QJsonObject o = d.object();
    const QDateTime kept = timeOf(o.value(QStringLiteral("kept")));
    for (const QJsonValue &v : o.value(QStringLiteral("passages")).toArray()) {
        const QJsonObject x = v.toObject();
        Finding f;
        f.what = What(numberOf(kKinds, x.value(QStringLiteral("kind")).toString(), int(What::Other)));
        f.from = From(numberOf(kFrom, x.value(QStringLiteral("from")).toString(), int(From::Backup)));
        f.id = x.value(QStringLiteral("document")).toString();
        f.title = x.value(QStringLiteral("title")).toString();
        f.when = timeOf(x.value(QStringLiteral("when")));
        f.copy = x.value(QStringLiteral("copy")).toString();
        f.kept = kept;
        for (const QJsonValue &t : x.value(QStringLiteral("texts")).toArray()) {
            Passage p;
            p.similar = t.toObject().value(QStringLiteral("like")).toBool();
            for (const QJsonValue &s : t.toObject().value(QStringLiteral("sentences")).toArray())
                if (!s.toString().isEmpty())
                    p.sentences << s.toString();
            projectcheck::complete(&p);
            if (p.sentences.isEmpty())
                continue;
            f.words += p.words;
            f.newWords += p.similar ? 0 : p.words;
            f.passages << p;
        }
        if (!f.passages.isEmpty())
            out->entries << f;
    }
    const QJsonObject dropped = o.value(QStringLiteral("dropped")).toObject();
    for (auto it = dropped.begin(); it != dropped.end(); ++it)
        if (const QDateTime t = timeOf(it.value()); t.isValid() && t > out->dropped.value(it.key()))
            out->dropped.insert(it.key(), t);
    return true;
}

namespace {

QJsonObject entryOf(const Finding &f, const QList<Passage> &passages)
{
    QJsonArray texts;
    for (const Passage &p : passages) {
        QJsonObject t{{QStringLiteral("sentences"), QJsonArray::fromStringList(p.sentences)}};
        if (p.similar)
            t.insert(QStringLiteral("like"), true);
        texts << t;
    }
    QJsonObject o{{QStringLiteral("kind"), QLatin1String(kKinds[int(f.what)])},
                  {QStringLiteral("from"), QLatin1String(kFrom[int(f.from)])},
                  {QStringLiteral("when"), stamp(f.when)},
                  {QStringLiteral("texts"), texts}};
    if (!f.id.isEmpty())
        o.insert(QStringLiteral("document"), f.id);
    if (!f.title.isEmpty())
        o.insert(QStringLiteral("title"), f.title);
    if (!f.copy.isEmpty())
        o.insert(QStringLiteral("copy"), QFileInfo(f.copy).fileName()); // (its name: a place on this computer says nothing on another one)
    return o;
}

QByteArray fileOf(const QJsonArray &passages, const QDateTime &now)
{
    return QJsonDocument(QJsonObject{{QStringLiteral("format"), 1}, {QStringLiteral("kept"), stamp(now)}, {QStringLiteral("passages"), passages}}).toJson(QJsonDocument::Compact);
}

} // namespace

QList<Part> partsOf(const QList<Finding> &findings, const QDateTime &now, const QStringList &taken)
{
    QList<Part> out;
    QJsonArray file;
    qsizetype size = 0;
    QStringList names = taken;
    // (two devices of a shared project may clean up in the same second: their files must not have one name)
    QString mark;
    for (int i = 0; i < 5; ++i)
        mark += QLatin1Char("ABCDEFGHJKLMNPQRSTUVWXYZ23456789"[QRandomGenerator::global()->bounded(32)]);
    const auto close = [&] {
        if (file.isEmpty())
            return;
        QString name;
        for (int n = int(out.size()) + 1; name.isEmpty() || names.contains(name, Qt::CaseInsensitive); ++n)
            name = QStringLiteral("%1-%2-%3.json").arg(now.toString(QStringLiteral("yyyyMMdd-HHmmss")), mark).arg(n, 3, 10, QLatin1Char('0'));
        names << name;
        out << Part{folderName() + QLatin1Char('/') + name, fileOf(file, now)};
        file = QJsonArray();
        size = 0;
    };
    for (const Finding &f : findings) {
        QList<Passage> now_; // what goes into this file
        const auto put = [&] {
            if (!now_.isEmpty())
                file << entryOf(f, now_);
            now_.clear();
        };
        for (const Passage &p : f.passages) {
            Passage part;
            part.similar = p.similar;
            for (const QString &s : p.sentences) {
                const qsizetype n = sizeOf(s);
                if (size > 0 && size + n > kMost) { // (a very long passage is cut between two sentences)
                    if (!part.sentences.isEmpty())
                        now_ << part;
                    part.sentences.clear();
                    put();
                    close();
                }
                part.sentences << s;
                size += n;
            }
            if (!part.sentences.isEmpty())
                now_ << part;
        }
        put();
    }
    close();
    return out;
}

QStringList namesIn(const QString &projectFolder)
{
    return QDir(projectFolder + QLatin1Char('/') + folderName()).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
}

bool write(const QString &projectFolder, const QList<Part> &parts, QString *error)
{
    if (parts.isEmpty())
        return true;
    const QString dir = projectFolder + QLatin1Char('/') + folderName();
    if (!QDir().mkpath(dir)) {
        *error = QCoreApplication::translate("qb::projectcheck", "The folder %1 could not be made.").arg(QDir::toNativeSeparators(dir));
        return false;
    }
    for (const Part &p : parts) {
        const QString path = projectFolder + QLatin1Char('/') + p.rel;
        if (QFileInfo::exists(path)) { // (never over one that is there)
            *error = QCoreApplication::translate("qb::projectcheck", "%1 is there already.").arg(QDir::toNativeSeparators(path));
            return false;
        }
        if (!safesave::writeFile(path, p.json, error))
            return false;
    }
    return true;
}

bool areThere(const QString &projectFolder, const QList<Part> &parts, QString *missing)
{
    for (const Part &p : parts) {
        QByteArray data;
        if (!vault::readFile(projectFolder + QLatin1Char('/') + p.rel, &data) || data != p.json) {
            *missing = p.rel;
            return false;
        }
    }
    return true;
}

bool drop(const QString &projectFolder, const Finding &entry, const QDateTime &now, QString *error)
{
    const QString path = projectFolder + QLatin1Char('/') + entry.file;
    QByteArray data;
    if (!isPart(entry.file) || !vault::readFile(path, &data, error))
        return false;
    QJsonObject o = QJsonDocument::fromJson(data).object();
    QJsonArray l = o.value(QStringLiteral("passages")).toArray();
    // (the entry itself is looked for, not its number: another device may have changed the file meanwhile)
    Content all;
    int at = -1;
    for (int i = 0; i < l.size() && at < 0; ++i) {
        Content one;
        QString why;
        if (parse(QJsonDocument(QJsonObject{{QStringLiteral("passages"), QJsonArray{l.at(i)}}}).toJson(), &one, &why) && one.entries.size() == 1) {
            const Finding &f = one.entries.first();
            bool same = f.what == entry.what && f.id == entry.id && f.when == entry.when && f.passages.size() == entry.passages.size();
            for (int k = 0; same && k < f.passages.size(); ++k)
                same = f.passages.at(k).sentences == entry.passages.at(k).sentences;
            if (same)
                at = i;
        }
    }
    if (at < 0) {
        *error = QCoreApplication::translate("qb::projectcheck", "It is not in the collection any more.");
        return false;
    }
    l.removeAt(at);
    QJsonObject dropped = o.value(QStringLiteral("dropped")).toObject();
    for (const Passage &p : entry.passages)
        for (const QString &s : p.sentences)
            if (const QString c = projectcheck::compared(s); !c.isEmpty())
                dropped.insert(markOf(c), stamp(now));
    o.insert(QStringLiteral("passages"), l);
    o.insert(QStringLiteral("dropped"), dropped);
    return safesave::writeFile(path, QJsonDocument(o).toJson(QJsonDocument::Compact), error);
}

} // namespace oldpassages
} // namespace qb
