#include "core/FontUse.h"

#include "core/collab/PathClass.h"
#include "core/crypto/Vault.h"

#include <QDateTime>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QXmlStreamReader>

#include <algorithm>

namespace qb {
namespace fontuse {

namespace {

void add(QStringList *out, const QString &family)
{
    const QString f = family.trimmed();
    if (!f.isEmpty() && f.size() <= 200 && !out->contains(f, Qt::CaseInsensitive))
        out->append(f);
}

// font-family:'X' of a style="..." (texts, styles, the html of an object)
void fromCss(const QString &text, QStringList *out)
{
    static const QRegularExpression re(QStringLiteral("font-family\\s*:\\s*(?:'([^'\\n]{1,200})'|\"([^\"\\n]{1,200})\"|&quot;([^&\\n]{1,200})&quot;|([^;\"'<>&\\n]{1,200}))"));
    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        QString f = m.captured(1);
        for (int i = 2; f.isEmpty() && i <= 4; ++i)
            f = m.captured(i);
        add(out, f.section(QLatin1Char(','), 0, 0).replace(QLatin1String("&amp;"), QLatin1String("&")));
    }
}

void fromJson(const QJsonValue &v, const QString &key, int depth, QStringList *out)
{
    if (depth > 60)
        return;
    if (v.isObject()) {
        const QJsonObject o = v.toObject();
        for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
            // the project's look: {"fonts": {"editor": "Family|12|0|0"}}
            if (key == QLatin1String("fonts") && it->isString())
                add(out, it->toString().section(QLatin1Char('|'), 0, 0));
            else
                fromJson(*it, it.key(), depth + 1, out);
        }
    } else if (v.isArray()) {
        for (const QJsonValue &x : v.toArray())
            fromJson(x, key, depth + 1, out);
    } else if (v.isString()) {
        const QString s = v.toString();
        if (s.contains(QLatin1String("font-family"), Qt::CaseInsensitive))
            fromCss(s, out);
        else if (key == QLatin1String("font") || key == QLatin1String("fontFamily") || key == QLatin1String("fontOverride"))
            add(out, s);
    }
}

void fromXml(const QByteArray &data, QStringList *out)
{
    QXmlStreamReader x(data);
    while (!x.atEnd()) {
        switch (x.readNext()) {
        case QXmlStreamReader::StartElement: {
            for (const QXmlStreamAttribute &a : x.attributes()) {
                const QString v = a.value().toString();
                if (v.contains(QLatin1String("font-family"), Qt::CaseInsensitive))
                    fromCss(v, out);
                else if ((a.name() == QLatin1String("font") || a.name() == QLatin1String("fontOverride")) && !v.contains(QLatin1Char(':')))
                    add(out, v); // (a style's font="font-size:14pt" names no family)
            }
            if (x.name() == QLatin1String("ScriptFormat"))
                fromJson(QJsonDocument::fromJson(x.readElementText(QXmlStreamReader::IncludeChildElements).toUtf8()).object(), QString(), 0, out);
            else if (x.name() == QLatin1String("DefaultFont")) // a mind map's
                add(out, x.readElementText(QXmlStreamReader::IncludeChildElements));
            break;
        }
        default:
            break;
        }
    }
}

// The fonts of the runs: the table {\fonttbl{\f0 Name;}...} and every \fN outside it that has text after it
void fromRtf(const QByteArray &d, QStringList *out)
{
    QMap<int, QString> table;
    QSet<int> used;
    struct Group {
        int font = -1, uc = 1;
        bool inTable = false, skip = false;
    };
    QList<Group> stack{Group()};
    int deff = 0, entry = -1, ucSkip = 0;
    QString name;
    const qsizetype n = d.size();
    auto textByte = [&](QChar c) {
        Group &g = stack.last();
        if (ucSkip > 0) {
            --ucSkip;
        } else if (g.inTable) {
            if (c == QLatin1Char(';')) {
                if (entry >= 0)
                    table.insert(entry, name.trimmed());
                name.clear();
            } else if (name.size() < 300) {
                name += c;
            }
        } else if (!g.skip) {
            used.insert(g.font >= 0 ? g.font : deff);
        }
    };
    for (qsizetype i = 0; i < n;) {
        const char c = d.at(i);
        if (c == '{') {
            if (stack.size() > 10000)
                return;
            stack.append(Group(stack.last()));
            ++i;
        } else if (c == '}') {
            if (stack.size() > 1)
                stack.removeLast();
            ++i;
        } else if (c == '\r' || c == '\n') {
            ++i;
        } else if (c != '\\') {
            Group &g = stack.last();
            if (g.skip && !g.inTable) { // (the data of a picture: only a brace or a control word ends it)
                while (i < n && d.at(i) != '\\' && d.at(i) != '{' && d.at(i) != '}')
                    ++i;
                ucSkip = 0;
                continue;
            }
            textByte(QLatin1Char(c));
            ++i;
        } else if (i + 1 >= n) {
            break;
        } else {
            const char k = d.at(i + 1);
            if (!((k >= 'a' && k <= 'z') || (k >= 'A' && k <= 'Z'))) {
                i += 2;
                if (k == '\'') {
                    bool ok = false;
                    const int b = d.mid(i, 2).toInt(&ok, 16);
                    i += 2;
                    if (ok)
                        textByte(QChar(ushort(b))); // (Windows' western letters: as Latin-1)
                } else if (k == '*') {
                    stack.last().inTable = false; // ({\*\falt ...} in an entry of the table)
                    stack.last().skip = true;
                } else if (k == '~' || k == '_' || k == '{' || k == '}' || k == '\\') {
                    textByte(k == '~' ? QChar(0xA0) : QLatin1Char(k));
                }
                continue;
            }
            qsizetype e = i + 1;
            while (e < n && ((d.at(e) >= 'a' && d.at(e) <= 'z') || (d.at(e) >= 'A' && d.at(e) <= 'Z')))
                ++e;
            const QByteArrayView word = QByteArrayView(d).sliced(i + 1, e - i - 1);
            const bool minus = e < n && d.at(e) == '-';
            qsizetype p = minus ? e + 1 : e;
            qint64 number = 0;
            const qsizetype digits = p;
            while (p < n && d.at(p) >= '0' && d.at(p) <= '9' && p - digits < 10)
                number = number * 10 + (d.at(p++) - '0');
            const bool hasNumber = p > digits;
            i = hasNumber ? p : e;
            if (i < n && d.at(i) == ' ')
                ++i;
            if (minus)
                number = -number;
            Group &g = stack.last();
            if (word == "fonttbl") {
                g.inTable = true;
            } else if (word == "stylesheet" || word == "colortbl" || word == "info" || word == "pict" || word == "listtable"
                       || word == "listoverridetable" || word == "header" || word == "footer" || word == "generator") {
                g.skip = true;
            } else if (word == "f" && hasNumber) {
                if (g.inTable) {
                    entry = int(number);
                    name.clear();
                } else {
                    g.font = int(number);
                }
            } else if (word == "deff" && hasNumber) {
                deff = int(number);
            } else if (word == "plain") {
                g.font = -1;
            } else if (word == "bin" && hasNumber && number > 0) {
                i = number > n - i ? n : i + qsizetype(number);
            } else if (word == "u" && hasNumber) {
                ucSkip = 0;
                textByte(QChar(ushort(number < 0 ? number + 65536 : number)));
                ucSkip = stack.last().uc;
            } else if (word == "uc") {
                g.uc = hasNumber ? qBound(0, int(number), 8) : 1;
            }
        }
    }
    for (auto it = table.constBegin(); it != table.constEnd(); ++it)
        if (used.contains(it.key()))
            add(out, it.value());
}

} // namespace

QStringList familiesIn(const QString &rel, const QByteArray &data)
{
    QStringList out;
    if (data.isEmpty())
        return out;
    const collab::PathInfo info = collab::classify(rel);
    const QString suffix = QFileInfo(rel).suffix().toLower();
    switch (info.kind) {
    case collab::PathKind::Index:
        fromXml(data, &out);
        break;
    case collab::PathKind::MindMap:
        fromXml(data, &out);
        break;
    case collab::PathKind::Text:
    case collab::PathKind::Notes:
        if (suffix == QLatin1String("rtf"))
            fromRtf(data, &out);
        else if (data.contains("font-family"))
            fromCss(QString::fromUtf8(data), &out);
        break;
    case collab::PathKind::Object:
    case collab::PathKind::ObjectSchema:
    case collab::PathKind::ToolData:
    case collab::PathKind::Settings:
        if (suffix == QLatin1String("json") && data.contains("ont"))
            fromJson(QJsonDocument::fromJson(data).object(), QString(), 0, &out);
        break;
    default:
        break;
    }
    return out;
}

QStringList filesToRead(const QString &folder)
{
    QStringList out;
    const QDir root(folder);
    // only the folders that hold such files: a project's pictures, media and snapshots are not walked through
    auto take = [&](const QString &sub, QDirIterator::IteratorFlags flags, const QStringList &names) {
        const QString at = sub.isEmpty() ? folder : root.filePath(sub);
        QDirIterator it(at, names, QDir::Files | QDir::NoSymLinks, flags);
        while (it.hasNext())
            out << root.relativeFilePath(it.next());
    };
    take(QString(), QDirIterator::NoIteratorFlags, {QStringLiteral("*.qbx")});
    const QStringList docs = QDir(root.filePath(QStringLiteral("content"))).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QString &d : docs)
        for (const char *name : {"text.md", "text.rtf", "notes.md", "notes.rtf", "mindmap.scap"}) {
            const QString rel = QStringLiteral("content/") + d + QLatin1Char('/') + QLatin1String(name);
            if (QFileInfo(root.filePath(rel)).isFile())
                out << rel;
        }
    take(QStringLiteral("objects"), QDirIterator::Subdirectories, {QStringLiteral("*.json")});
    take(QStringLiteral("tooldata"), QDirIterator::Subdirectories, {QStringLiteral("*.json")});
    take(QStringLiteral("settings"), QDirIterator::NoIteratorFlags, {QStringLiteral("*.json")});
    out.removeIf([](const QString &rel) {
        switch (collab::classify(rel).kind) {
        case collab::PathKind::Index:
        case collab::PathKind::Text:
        case collab::PathKind::Notes:
        case collab::PathKind::MindMap:
        case collab::PathKind::Object:
        case collab::PathKind::ObjectSchema:
        case collab::PathKind::ToolData:
        case collab::PathKind::Settings:
            return false;
        default:
            return true;
        }
    });
    std::sort(out.begin(), out.end());
    return out;
}

void Scan::start()
{
    m_files = filesToRead(m_folder);
    m_at = 0;
    const QSet<QString> now(m_files.constBegin(), m_files.constEnd());
    m_known.removeIf([&now](const QHash<QString, Known>::iterator &it) { return !now.contains(it.key()); });
}

bool Scan::next()
{
    while (m_at < m_files.size()) {
        const QString rel = m_files.at(m_at++);
        const QString path = m_folder + QLatin1Char('/') + rel;
        const QFileInfo fi(path);
        const qint64 size = fi.size(), time = fi.lastModified().toMSecsSinceEpoch();
        Known &k = m_known[rel];
        if (k.size == size && k.time == time)
            continue;
        QByteArray data; // (decrypted in an encrypted project)
        if (!vault::readFile(path, &data))
            continue; // read again the next time: what it named before stays
        k = Known{size, time, familiesIn(rel, data)};
        ++m_read;
        return m_at < m_files.size();
    }
    return false;
}

QHash<QString, int> Scan::result() const
{
    QHash<QString, int> out;
    QHash<QString, QString> spelled; // lower case -> as written first
    QStringList files = m_known.keys();
    std::sort(files.begin(), files.end());
    for (const QString &rel : std::as_const(files))
        for (const QString &f : m_known.value(rel).families) {
            const QString key = f.toLower();
            if (!spelled.contains(key))
                spelled.insert(key, f);
            out[spelled.value(key)] += 1;
        }
    return out;
}

} // namespace fontuse
} // namespace qb
