#include "core/Series.h"
#include "core/ProjectCheck.h"

#include "core/Backup.h"
#include "core/BackupFonts.h"
#include "core/BinderItem.h"
#include "core/FontFile.h"
#include "core/FontUse.h"
#include "core/PathSafety.h"
#include "core/OldPassages.h"
#include "core/Project.h"
#include "core/SystemMemory.h"
#include "core/Zip.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Vault.h"
#include "text/MarkdownIO.h"
#include "text/RtfIO.h"
#include "text/TextProps.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFragment>
#include <QTimeZone>
#include <QUrl>
#include <QVector>
#include <QXmlStreamReader>
#include <algorithm>
#include <array>

namespace qb {
namespace projectcheck {

namespace {

constexpr int kDown = 4;               // levels below a folder that is looked into
constexpr int kMostFolders = 4000;     // a whole drive that somebody chose
constexpr int kMostCopies = 2000;
constexpr int kKeptSnapshots = 3;      // "the newest three of each document"
constexpr qint64 kLargest = qint64(1) << 30; // an encrypted backup is decrypted in memory
constexpr qint64 kPart = 1024 * 1024;
constexpr qint64 kReadWhole = 256 * 1024 * 1024; // a backup up to this size is read at once, and its file is closed again

QString say(const char *text) { return QCoreApplication::translate("qb::projectcheck", text); }

QString baseName(const QString &rel) { return rel.section(QLatin1Char('/'), -1); }
QString suffixOf(const QString &rel) { return baseName(rel).section(QLatin1Char('.'), -1).toLower(); }

bool isPicture(const QString &rel)
{
    static const QSet<QString> l{QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("gif"), QStringLiteral("bmp"), QStringLiteral("webp"),
                                 QStringLiteral("svg"), QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("ico"), QStringLiteral("heic"), QStringLiteral("avif")};
    return l.contains(suffixOf(rel));
}

QByteArray sha(const QByteArray &data) { return QCryptographicHash::hash(data, QCryptographicHash::Sha256); }

// Whether an old copy is a text (what the program writes is RTF or UTF-8): a PDF or a recording must not be cut into sentences
bool isText(const QByteArray &data) { return rtf::looksLikeRtf(data) || (!data.startsWith("%PDF") && !data.contains('\0') && QUtf8StringView(data).isValidUtf8()); }

// the time in a name: "... 2026-12-30 15-35-02 ..." (a backup, a kept copy), "20261230-153502.md" (a snapshot)
QDateTime timeIn(const QString &name)
{
    static const QRegularExpression named(QStringLiteral("(\\d{4}-\\d{2}-\\d{2} \\d{2}-\\d{2}-\\d{2})"));
    if (const QRegularExpressionMatch m = named.match(name); m.hasMatch())
        return QDateTime::fromString(m.captured(1), QStringLiteral("yyyy-MM-dd HH-mm-ss"));
    static const QRegularExpression snap(QStringLiteral("^(\\d{8}-\\d{6})"));
    if (const QRegularExpressionMatch m = snap.match(name); m.hasMatch())
        return QDateTime::fromString(m.captured(1), QStringLiteral("yyyyMMdd-HHmmss"));
    return QDateTime();
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// sentences

QString compared(const QString &sentence)
{
    QString out;
    out.reserve(sentence.size());
    bool space = false, word = false, pairs = false;
    for (const QChar c : sentence) {
        const char16_t u = c.unicode();
        if (c.isSpace()) {
            space = !out.isEmpty();
            continue;
        }
        // (what no reader sees: soft hyphen, zero-width signs, the place of a picture)
        if (u == 0x00AD || (u >= 0x200B && u <= 0x200F) || u == 0x2060 || u == 0xFEFF || u == 0xFFFC)
            continue;
        if (space) {
            out += QLatin1Char(' ');
            space = false;
        }
        switch (u) {
        case 0x201C: case 0x201D: case 0x201E: case 0x201F: case 0x00AB: case 0x00BB: case 0x2033: out += QLatin1Char('"'); continue;
        case 0x2018: case 0x2019: case 0x201A: case 0x201B: case 0x2039: case 0x203A: case 0x2032: out += QLatin1Char('\''); continue;
        case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2015: case 0x2212: out += QLatin1Char('-'); continue;
        case 0x2026: out += QLatin1String("..."); continue;
        default: break;
        }
        word = word || c.isLetterOrNumber() || c.isSurrogate();
        pairs = pairs || c.isSurrogate();
        out += c;
    }
    if (pairs) // (half a pair becomes the sign for "unknown", as in every file that is written)
        out = QString::fromUtf8(out.toUtf8());
    return word ? out.normalized(QString::NormalizationForm_C) : QString();
}

QStringList sentencesOf(const QString &text)
{
    const auto ends = [](QChar c) { return c == QLatin1Char('.') || c == QLatin1Char('!') || c == QLatin1Char('?') || c.unicode() == 0x2026 || c.unicode() == 0x3002 || c.unicode() == 0xFF01 || c.unicode() == 0xFF1F; };
    const auto closes = [](QChar c) {
        const char16_t u = c.unicode();
        return u == '"' || u == '\'' || u == ')' || u == ']' || u == '*' || (u >= 0x2018 && u <= 0x201F) || u == 0x00AB || u == 0x00BB || u == 0x2039 || u == 0x203A || u == 0x300D || u == 0x300F;
    };
    QStringList out;
    qsizetype from = 0;
    const qsizetype n = text.size();
    for (qsizetype i = 0; i < n; ++i) {
        const QChar c = text.at(i);
        const bool line = c == QLatin1Char('\n') || c == QChar::LineSeparator || c == QChar::ParagraphSeparator;
        qsizetype to = i + 1;
        if (!line) {
            if (!ends(c))
                continue;
            while (to < n && ends(text.at(to)))
                ++to;
            while (to < n && closes(text.at(to)))
                ++to;
            // ("3.5", "www.example.org": no end of a sentence; Chinese and Japanese put no space behind theirs)
            if (to < n && !text.at(to).isSpace() && c.unicode() < 0x3000) {
                i = to - 1;
                continue;
            }
            while (to < n && text.at(to).isSpace() && text.at(to) != QLatin1Char('\n') && text.at(to) != QChar::LineSeparator && text.at(to) != QChar::ParagraphSeparator)
                ++to;
        }
        out << text.mid(from, to - from);
        from = to;
        i = to - 1;
    }
    if (from < n)
        out << text.mid(from);
    return out;
}

// ---------------------------------------------------------------------------------------------------------------------
// the texts in a file

namespace {

// The body, and apart from it what is written into it or beside it: annotations, footnotes, comments. An annotation in the middle of a sentence does not
// make another sentence of it
void ofDocument(const QTextDocument &doc, Piece base, QList<Piece> &out)
{
    QString body, note;
    QStringList notes;
    QSet<QString> linked;
    const auto endNote = [&] {
        if (!note.trimmed().isEmpty())
            notes << note;
        note.clear();
    };
    for (QTextBlock b = doc.begin(); b.isValid(); b = b.next()) {
        if (b != doc.begin())
            body += QLatin1Char('\n');
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment f = it.fragment();
            if (!f.isValid())
                continue;
            const QTextCharFormat cf = f.charFormat();
            const NoteKind k = NoteKind(cf.property(props::NoteKind).toInt());
            if (k == NoteKind::InlineAnnotation || k == NoteKind::InlineFootnote) {
                note += f.text();
                continue;
            }
            endNote();
            body += f.text();
            if (isLinkedNote(k)) {
                const QString t = cf.stringProperty(props::NoteText);
                if (!t.trimmed().isEmpty() && !linked.contains(t)) {
                    linked.insert(t);
                    notes << t;
                }
            }
        }
        endNote();
    }
    body.replace(QChar::LineSeparator, QLatin1Char('\n'));
    base.text = body;
    out << base;
    base.what = What::Comment;
    for (const QString &t : std::as_const(notes)) {
        base.text = t;
        out << base;
    }
}

void stringsIn(const QJsonValue &v, const QString &name, QStringList &out)
{
    static const QSet<QString> noText{QStringLiteral("id"), QStringLiteral("category"), QStringLiteral("folder"), QStringLiteral("color"), QStringLiteral("created"), QStringLiteral("modified"),
                                      QStringLiteral("sheet"), QStringLiteral("type"), QStringLiteral("parent"), QStringLiteral("targets"), QStringLiteral("format")};
    if (noText.contains(name))
        return;
    if (v.isString()) {
        out << v.toString();
    } else if (v.isArray()) {
        for (const QJsonValue &x : v.toArray())
            stringsIn(x, QString(), out);
    } else if (v.isObject()) {
        const QJsonObject o = v.toObject();
        for (auto it = o.begin(); it != o.end(); ++it)
            stringsIn(it.value(), it.key(), out);
    }
}

// What stands behind the place where an XML file is damaged: its words without the tags, so that nothing in it is passed over
void restOf(const QByteArray &data, const QXmlStreamReader &x, Piece base, QList<Piece> &out)
{
    if (!x.hasError())
        return;
    static const QRegularExpression tag(QStringLiteral("<[^>]*>?"));
    QString rest = QString::fromUtf8(data).mid(qMax<qint64>(0, x.characterOffset() - 200)); // (a little of what was read is no harm)
    rest = rest.mid(qMax<qsizetype>(0, rest.indexOf(QLatin1Char('<'))));
    rest.replace(tag, QStringLiteral("\n"));
    rest.replace(QLatin1String("&lt;"), QLatin1String("<")).replace(QLatin1String("&gt;"), QLatin1String(">")).replace(QLatin1String("&quot;"), QLatin1String("\"")).replace(QLatin1String("&apos;"), QLatin1String("'")).replace(QLatin1String("&amp;"), QLatin1String("&"));
    if (rest.trimmed().isEmpty())
        return;
    base.what = What::Other;
    base.text = rest;
    out << base;
}

// the project file: titles, synopses, and the other words that the writer gave
void ofIndex(const QByteArray &data, QList<Piece> &out, QHash<QString, QString> *types)
{
    QXmlStreamReader x(data);
    QStringList ids, elements;
    QHash<QString, QString> titles;
    QList<Piece> later; // (synopses come with the title of their document)
    QStringList names;
    while (!x.atEnd()) {
        switch (x.readNext()) {
        case QXmlStreamReader::StartElement: {
            const QString e = x.name().toString();
            const QXmlStreamAttributes a = x.attributes();
            elements << e;
            if (e == QLatin1String("Item")) {
                ids << a.value(QLatin1String("id")).toString();
                if (types)
                    types->insert(ids.last(), a.value(QLatin1String("type")).toString());
            } else if (e == QLatin1String("B")) {
                names << a.value(QLatin1String("title")).toString();
            } else if (e == QLatin1String("Collection")) {
                names << a.value(QLatin1String("name")).toString();
            } else if (e == QLatin1String("Field")) {
                names << a.value(QLatin1String("title")).toString() << a.value(QLatin1String("default")).toString();
            } else if (e == QLatin1String("Pronunciation")) {
                names << a.value(QLatin1String("word")).toString() << a.value(QLatin1String("spoken")).toString();
            }
            break;
        }
        case QXmlStreamReader::EndElement:
            if (x.name() == QLatin1String("Item") && !ids.isEmpty())
                ids.removeLast();
            if (!elements.isEmpty())
                elements.removeLast();
            break;
        case QXmlStreamReader::Characters: {
            const QString e = elements.value(elements.size() - 1);
            const QString t = x.text().toString();
            if (t.trimmed().isEmpty())
                break;
            if (!ids.isEmpty()) {
                Piece p;
                p.id = ids.last();
                p.text = t;
                if (e == QLatin1String("Title")) {
                    titles[p.id] += t;
                } else if (e == QLatin1String("Synopsis") || e == QLatin1String("F")) {
                    p.what = What::Synopsis;
                    later << p;
                }
            } else if (e == QLatin1String("Keyword") || e == QLatin1String("Label") || e == QLatin1String("Status") || e == QLatin1String("Type") || e == QLatin1String("Option")) {
                names << t;
            }
            break;
        }
        default:
            break;
        }
    }
    for (auto it = titles.cbegin(); it != titles.cend(); ++it) {
        Piece p;
        p.what = What::Title;
        p.id = it.key();
        p.title = p.text = it.value();
        out << p;
    }
    for (Piece p : std::as_const(later)) {
        p.title = titles.value(p.id);
        out << p;
    }
    names.removeAll(QString());
    if (!names.isEmpty()) {
        Piece p;
        p.what = What::Names;
        p.text = names.join(QLatin1Char('\n'));
        out << p;
    }
    restOf(data, x, Piece(), out);
}

void ofMindMap(const QByteArray &data, const Piece &base, QList<Piece> &out)
{
    static const QSet<QString> look{QStringLiteral("Appearance"), QStringLiteral("Icons"), QStringLiteral("Formatting"), QStringLiteral("ConnectionLooks"), QStringLiteral("NoteStyles"), QStringLiteral("UISettings"),
                                    QStringLiteral("Magnetic"), QStringLiteral("ConnectedNoteIDs"), QStringLiteral("PointsToNoteIDs"), QStringLiteral("QuillbinderBackground"), QStringLiteral("Image"), QStringLiteral("Picture")};
    QXmlStreamReader x(data);
    int off = 0;
    while (!x.atEnd()) {
        switch (x.readNext()) {
        case QXmlStreamReader::StartElement:
            if (off > 0 || look.contains(x.name().toString()))
                ++off;
            break;
        case QXmlStreamReader::EndElement:
            if (off > 0)
                --off;
            break;
        case QXmlStreamReader::Characters:
            if (off == 0 && !x.text().trimmed().isEmpty() && x.text().size() < 200000) {
                Piece p = base;
                p.text = x.text().toString();
                out << p;
            }
            break;
        default:
            break;
        }
    }
    restOf(data, x, base, out);
}

struct Role {
    enum Is { Live, Snapshot, Old, Nothing, File, Collected } is = Nothing; // File: compared by its bytes (a picture, a recording); Collected: "Old Passages"
    What what = What::Other;
    From from = From::KeptAside;
    QString id, title;
    Area area = Area::Unknown;
};

bool isLayout(const QString &name) { return name == QLatin1String("ui.json") || (name.startsWith(QLatin1String("ui-")) && name.endsWith(QLatin1String(".json"))); }

// "content-<id>-text (other version 2026-12-30 16-41-02).md", "Chapter 3 text (other version ...).rtf"
void keptAside(const QString &name, Role &r)
{
    // "content-<document>-text (other version ...).rtf"; and a sync program's copy that was moved here: "content-<document>-text-OFFICE.rtf"
    static const QRegularExpression byId(QStringLiteral("^content-([0-9A-Za-z-]+?)-(text|notes|mindmap)[ .(~-]"));
    if (const QRegularExpressionMatch m = byId.match(name); m.hasMatch()) {
        r.id = m.captured(1);
        r.what = m.captured(2) == QLatin1String("text") ? What::Text : m.captured(2) == QLatin1String("notes") ? What::Notes : What::MindMap;
        return;
    }
    const QString end = suffixOf(name);
    r.what = end == QLatin1String("qbx") ? What::Title : end == QLatin1String("scap") ? What::MindMap : end == QLatin1String("json") ? What::Object : What::Text;
    r.title = name.section(QLatin1String(" ("), 0, 0);
}

Role roleOf(const QString &rel)
{
    Role r;
    const QStringList parts = rel.split(QLatin1Char('/'));
    const QString top = parts.first(), name = parts.last();
    const auto old = [&](Area a, From f) {
        r.is = Role::Old;
        r.area = a;
        r.from = f;
    };
    const bool kept = rel.startsWith(QLatin1String("settings/conflicts/content-")); // (its name says whose it is, whatever a sync program added)
    if (const QString original = kept ? QString() : originalOf(rel); !original.isEmpty()) {
        const Role o = roleOf(original);
        r = o;
        if (o.area == Area::Unknown) { // (a copy of a file that is not Quillbinder's: nobody reads it, so it stays)
            r.is = Role::Nothing;
            return r;
        }
        r.area = Area::SyncCopies;
        r.from = From::SyncCopy;
        r.is = o.is == Role::Live || o.is == Role::Old || o.is == Role::Snapshot ? Role::Old : o.is; // (a copy of a part of the collection stays Collected)
        return r;
    }
    if (name.endsWith(QLatin1String(".qbstage")) || name.endsWith(QLatin1String(".qbconvert"))) {
        old(Area::Leftovers, From::KeptAside);
        if (parts.size() == 3 && top == QLatin1String("content")) {
            r.id = parts.at(1);
            r.what = name.startsWith(QLatin1String("notes")) ? What::Notes : What::Text;
        }
        return r;
    }
    if (parts.size() == 1) {
        r.area = Area::Project;
        if (name.endsWith(QLatin1String(".qbx"))) {
            r.is = Role::Live;
            r.what = What::Title;
        } else if (name.contains(QLatin1String(".qbx.damaged-"))) {
            old(Area::Leftovers, From::SpareCopy);
            r.what = What::Title;
        } else if (name != QLatin1String("contents-by-title.txt") && name != crypto::markerName() && name != QLatin1String("livesync-replica.json")) {
            r.area = Area::Unknown;
        }
        return r;
    }
    if (top == QLatin1String("content")) {
        r.id = parts.at(1);
        r.area = Area::Texts;
        if (parts.size() == 3 && (name.startsWith(QLatin1String("text.")) || name.startsWith(QLatin1String("notes.")))) {
            r.is = Role::Live;
            r.what = name.startsWith(QLatin1String("text.")) ? What::Text : What::Notes;
        } else if (parts.size() == 3 && name == QLatin1String("mindmap.scap")) {
            r.is = Role::Live;
            r.what = What::MindMap;
        } else if (parts.size() == 3 && name.startsWith(QLatin1String("file."))) {
            r.is = Role::File;
            r.area = Area::Media;
        } else if (parts.size() >= 3) {
            r.is = Role::File;
            r.area = isPicture(name) ? Area::Pictures : Area::Unknown;
        } else {
            r.area = Area::Unknown;
        }
        return r;
    }
    if (top == QLatin1String("snapshots")) {
        r.area = Area::Snapshots;
        r.id = parts.at(1);
        if (parts.size() == 3 && !timeIn(name).isNull() && (name.endsWith(QLatin1String(".md")) || name.endsWith(QLatin1String(".rtf")))) {
            r.is = Role::Snapshot;
            r.what = What::Text;
            r.from = From::Snapshot;
        }
        return r;
    }
    if (top == QLatin1String("settings")) {
        r.area = Area::Project;
        if (parts.size() > 2) {
            if (parts.at(1) == QLatin1String("conflicts") || parts.at(1).startsWith(QLatin1String("unreadable save journal"))) {
                old(Area::KeptAside, From::KeptAside);
                keptAside(name, r);
                if (isPicture(name))
                    r.is = Role::File;
            } else {
                r.area = Area::Unknown;
            }
        } else if (name.startsWith(QLatin1String("spare-copy"))) {
            old(Area::SpareCopies, From::SpareCopy);
            r.what = What::Title;
        } else if (isLayout(name)) {
            r.area = Area::Layouts;
        }
        return r;
    }
    if (top == QLatin1String("objects")) {
        r.area = Area::Objects;
        if (name.endsWith(QLatin1String(".json"))) {
            r.is = Role::Live;
            r.what = What::Object;
            r.id = name.chopped(5);
        } else if (parts.at(1) == QLatin1String("images")) {
            r.is = Role::File;
            r.area = Area::Pictures;
        } else {
            r.area = Area::Unknown;
        }
        return r;
    }
    if (oldpassages::isPart(rel)) {
        r.is = Role::Collected;
        r.area = Area::Collection;
        return r;
    }
    if (top == QLatin1String("tooldata")) {
        r.area = Area::Project;
        if (name.endsWith(QLatin1String(".json"))) {
            r.is = Role::Live;
            r.what = What::Other;
        }
        return r;
    }
    if (top == fontfile::folderName()) {
        r.area = Area::Fonts;
        return r;
    }
    if (top == QLatin1String("livesync") || top == QLatin1String("livesync-local")) {
        r.area = Area::LiveSync;
        // livesync/protective/<document>/<time>-<n>/text.md; and in livesync-local/earlier/<date and time>/ what an earlier sharing left (0.114.0)
        if (const qsizetype at = parts.size() - 4; at >= 1 && parts.at(at) == QLatin1String("protective") && (at == 1 || (at == 3 && parts.at(1) == QLatin1String("earlier")))) {
            r.area = Area::LiveSyncKept;
            if (name.startsWith(QLatin1String("text.")) || name.startsWith(QLatin1String("notes."))) {
                old(Area::LiveSyncKept, From::LiveSync);
                r.id = parts.at(at + 1);
                r.what = name.startsWith(QLatin1String("text.")) ? What::Text : What::Notes;
            }
        }
        // a recovery draft: it stays until the writer decides, and its text is compared
        if (parts.size() >= 4 && parts.at(parts.size() - 3) == QLatin1String("recovery") && (name == QLatin1String("text") || name == QLatin1String("notes"))) {
            old(Area::LiveSync, From::LiveSync);
            r.what = name == QLatin1String("text") ? What::Text : What::Notes;
            r.title = say(QT_TRANSLATE_NOOP("qb::projectcheck", "Recovery draft"));
        }
        return r;
    }
    if (top == QLatin1String("conflicts")) {
        r.area = Area::Questions;
        return r;
    }
    if (top == QLatin1String("keys")) {
        r.area = Area::Project;
        return r;
    }
    return r;
}

QList<Piece> piecesAs(const Role &role, const QString &rel, const QByteArray &data, QHash<QString, QString> *types)
{
    QList<Piece> out;
    Piece base;
    base.what = role.what;
    base.id = role.id;
    base.title = role.title;
    if (role.is == Role::Collected) {
        oldpassages::Content c;
        QString why;
        oldpassages::parse(data, &c, &why);
        for (const Finding &f : std::as_const(c.entries))
            for (const Passage &p : f.passages) {
                Piece x;
                x.what = f.what;
                x.id = f.id;
                x.title = f.title;
                x.text = p.text;
                x.cut = p.sentences;
                x.when = f.when;
                out << x;
            }
        return out;
    }
    if (rtf::looksLikeRtf(data)) {
        QTextDocument doc;
        doc.setUndoRedoEnabled(false);
        rtf::ReadOptions o;
        o.keepFormatting = false;
        rtf::read(data, &doc, Formatting(), o);
        ofDocument(doc, base, out);
        return out;
    }
    const QByteArray head = data.left(4096).trimmed();
    const QString end = suffixOf(rel);
    if (head.contains('\0')) // (a picture that a save left behind)
        return out;
    if (head.startsWith("<?xml") || head.startsWith("<QuillbinderProject") || head.startsWith("<ScappleDocument") || end == QLatin1String("scap") || end == QLatin1String("qbx")) {
        if (head.contains("<ScappleDocument") || end == QLatin1String("scap")) {
            base.what = What::MindMap;
            ofMindMap(data, base, out);
        } else {
            ofIndex(data, out, types);
        }
        return out;
    }
    if (end == QLatin1String("json") || (head.startsWith('{') && role.what == What::Object)) {
        const QJsonDocument d = QJsonDocument::fromJson(data);
        QStringList l;
        if (series::isPart(rel) && d.isObject()) { // 0.116.0: what the books say now (the earlier values are kept for a while only)
            const QJsonObject entries = d.object().value(QStringLiteral("entries")).toObject();
            for (const QJsonValue &e : entries)
                for (const QJsonValue &v : e.toObject().value(QStringLiteral("now")).toArray())
                    stringsIn(v.toObject().value(QStringLiteral("value")), QString(), l);
        } else if (d.isObject()) {
            base.title = d.object().value(QStringLiteral("name")).toString();
            stringsIn(d.object(), QString(), l);
        } else if (d.isArray()) {
            stringsIn(d.array(), QString(), l);
        } else { // (a damaged one: what stands in it as it is)
            l << QString::fromUtf8(data);
        }
        if (role.what == What::Object && role.id == QLatin1String("schema"))
            base.what = What::Names;
        base.text = l.join(QLatin1Char('\n'));
        out << base;
        return out;
    }
    QTextDocument doc;
    doc.setUndoRedoEnabled(false);
    QString text = QString::fromUtf8(data);
    if (static const QString plainNotes = QStringLiteral("<!--qb-plain-notes-->\n"); text.startsWith(plainNotes)) // (a mark of the program in the first line of notes)
        text.remove(0, plainNotes.size());
    md::read(text, &doc, Formatting());
    ofDocument(doc, base, out);
    return out;
}

} // namespace

QList<Piece> piecesOf(const QString &rel, const QByteArray &data) { return piecesAs(roleOf(rel), rel, data, nullptr); }

// ---------------------------------------------------------------------------------------------------------------------
// a sync program's copies

QString relativeTo(const QString &folder, const QString &file) { return file.mid(folder.size() + (folder.endsWith(QLatin1Char('/')) ? 0 : 1)); }

QString originalOf(const QString &rel)
{
    const QString name = baseName(rel), at = rel.left(rel.size() - name.size());
    const QString end = name.contains(QLatin1Char('.')) ? QLatin1Char('.') + name.section(QLatin1Char('.'), -1) : QString();
    // OneDrive for Linux: "text-Workshop-safeBackup-0001.md"; Syncthing: "text.sync-conflict-20261230-153502-ABCDEFG.md"; Dropbox, Nextcloud, pCloud:
    // "text (Anna's conflicted copy 2026-12-30).md", "text (conflicted copy 2026-12-30 153502).md"
    static const QRegularExpression oneDrive(QStringLiteral("^(.+?)-[^/]*safeBackup-\\d{2,}(?:\\.[^./]*)?$"));
    static const QRegularExpression syncthing(QStringLiteral("^(.+?)[.~]sync-conflict-\\d{8}-\\d{6}(?:-[A-Z0-9]+)?(?:\\.[^./]*)?$"));
    static const QRegularExpression conflicted(QStringLiteral("^(.+?) \\([^()/]*(?:conflicted copy|conflict|in Konflikt stehende Kopie|Konflikt)[^()/]*\\)(?:\\.[^./]*)?$"), QRegularExpression::CaseInsensitiveOption);
    // a copy named with the computer ("text-LAPTOP7.md", OneDrive for Windows) or a number ("text (1).md", Google Drive): only where the program's own names
    // are known, so that nothing else is taken for a copy
    static const QRegularExpression ofText(QStringLiteral("^content/[^/]+/(text|notes|mindmap)(?:-[^/]+| \\(\\d+\\)| \\d+)\\.(md|rtf|scap)$"));
    for (const QRegularExpression *x : {&oneDrive, &syncthing, &conflicted}) {
        const QRegularExpressionMatch m = x->match(name);
        if (!m.hasMatch())
            continue;
        QString stem = m.captured(1);
        // (the names that the program gives begin with one of these; a computer's name can have hyphens as well)
        for (const char *known : {"spare-copy-2", "spare-copy-3", "spare-copy", "backup-id", "scrivener-sync", "lock"})
            if (name.startsWith(QLatin1String(known) + QLatin1Char('-')) && x == &oneDrive) {
                stem = QLatin1String(known);
                break;
            }
        if (static const QRegularExpression layout(QStringLiteral("^(ui-[0-9a-f]{16})-")); x == &oneDrive)
            if (const QRegularExpressionMatch l = layout.match(name); l.hasMatch())
                stem = l.captured(1);
        if (static const QRegularExpression project(QStringLiteral("^(.+)-[^-/]+-safeBackup-\\d+\\.qbx$")); x == &oneDrive && !rel.contains(QLatin1Char('/')))
            if (const QRegularExpressionMatch l = project.match(name); l.hasMatch())
                stem = l.captured(1);
        return at + stem + (stem == QLatin1String("lock") ? QString() : end);
    }
    if (const QRegularExpressionMatch m = ofText.match(rel); m.hasMatch())
        return at + m.captured(1) + end;
    return QString();
}

// ---------------------------------------------------------------------------------------------------------------------

Options optionsFor(const Project *p, const QString &backupFolder)
{
    Options o;
    o.folder = p->folderPath();
    o.projectId = backup::projectId(p);
    o.nameStart = backup::nameStart(p);
    o.deviceCode = backup::deviceCode();
    o.backupFolder = backupFolder;
    if (!backupFolder.isEmpty())
        o.backups = backup::waitingBackupsFor(p, backupFolder) + backup::formerBackupsFor(p, backupFolder);
    o.now = QDateTime::currentDateTime();
    return o;
}

const AreaSum *Result::area(Area a) const
{
    for (const AreaSum &s : areas)
        if (s.area == a)
            return &s;
    return nullptr;
}

bool couldGo(Area a)
{
    return a == Area::PicturesUnused || a == Area::FontsUnused || a == Area::KeptAside || a == Area::SyncCopies || a == Area::Leftovers || a == Area::LayoutsOld || a == Area::LiveSyncKept;
}

namespace {

QStringList wordsOf(const QString &compared)
{
    QStringList l;
    QString w;
    for (const QChar c : compared) {
        if (c.isLetterOrNumber()) {
            w += c.toLower();
        } else if (!w.isEmpty() && c != QLatin1Char('\'')) {
            l << w;
            w.clear();
        }
    }
    if (!w.isEmpty())
        l << w;
    return l;
}

} // namespace

void complete(Passage *p)
{
    p->text.clear();
    p->words = 0;
    for (const QString &s : std::as_const(p->sentences)) {
        const bool line = s.startsWith(QLatin1Char('\n'));
        p->text += (p->text.isEmpty() ? QString() : line ? QStringLiteral("\n") : QStringLiteral(" ")) + (line ? s.mid(1) : s);
        p->words += int(wordsOf(compared(s)).size());
    }
}

QString asideFolderName(const QString &projectId) { return QStringLiteral("Quillbinder put aside #") + projectId; }
bool isAsideFolder(const QString &name) { return name.startsWith(QLatin1String("Quillbinder put aside #")); }

qint64 Result::freeInProject() const
{
    qint64 n = 0;
    for (const AreaSum &s : areas)
        if (couldGo(s.area))
            n += s.bytes;
    return n;
}

qint64 Result::freeInBackups() const
{
    qint64 n = 0;
    for (const Copy &c : copies)
        if (c.rule == Copy::CouldGo)
            n += c.bytes;
    return n;
}

QList<bool> keptByRule(const QList<QDateTime> &when, const QDate &today)
{
    QList<int> order(when.size());
    for (int i = 0; i < order.size(); ++i)
        order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return when.at(a) > when.at(b); });
    QList<bool> stays(when.size(), false);
    QSet<QString> have;
    int n = 0;
    for (const int i : std::as_const(order)) {
        const QDate d = when.at(i).date();
        bool keep = !d.isValid() || n++ < 10;
        if (d.isValid()) {
            const qint64 age = d.daysTo(today);
            const auto first = [&](const QString &span) {
                const bool is = !have.contains(span);
                have.insert(span);
                return is;
            };
            // (each asked for its own: the last one of a day is the last one of its month and its year as well)
            const bool day = first(d.toString(QStringLiteral("yyyy-MM-dd"))) && age <= 30;
            const bool month = first(d.toString(QStringLiteral("yyyy-MM"))) && d.addYears(1) >= today;
            const bool year = first(d.toString(QStringLiteral("yyyy")));
            keep = keep || day || month || year;
        }
        stays[i] = keep;
    }
    return stays;
}

// ---------------------------------------------------------------------------------------------------------------------
// the look

namespace {

// Whether most words of a sentence stand in one sentence of the project, in their order
class Similar
{
public:
    void add(const QString &compared)
    {
        const QVector<int> w = numbers(wordsOf(compared), true);
        if (w.size() < 3)
            return;
        const int at = int(m_all.size());
        m_all << w;
        for (int i = 0; i + 2 < w.size(); ++i) {
            QVector<int> &l = m_grams[gram(w, i)];
            if (l.size() < kMost && (l.isEmpty() || l.last() != at))
                l << at;
        }
    }
    bool has(const QString &compared)
    {
        const QStringList words = wordsOf(compared);
        const QVector<int> w = numbers(words, false);
        if (w.size() < 3)
            return false;
        QHash<int, int> votes;
        for (int i = 0; i + 2 < w.size(); ++i)
            if (w.at(i) >= 0 && w.at(i + 1) >= 0 && w.at(i + 2) >= 0)
                for (const int s : m_grams.value(gram(w, i)))
                    ++votes[s];
        QList<QPair<int, int>> best; // (votes, sentence)
        for (auto it = votes.cbegin(); it != votes.cend(); ++it)
            best << qMakePair(it.value(), it.key());
        std::sort(best.begin(), best.end(), [](const auto &a, const auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
        for (int i = 0; i < qMin(5, int(best.size())); ++i)
            if (3 * common(w, m_all.at(best.at(i).second)) >= 2 * w.size()) // (two thirds: a sentence that lost its second half is not hidden)
                return true;
        return false;
    }

private:
    static constexpr int kMost = 200; // "and then he": in so many sentences that it says nothing
    static quint64 gram(const QVector<int> &w, int i) { return (quint64(w.at(i)) << 42) ^ (quint64(w.at(i + 1)) << 21) ^ quint64(w.at(i + 2)); }
    QVector<int> numbers(const QStringList &words, bool make)
    {
        QVector<int> out;
        for (const QString &w : words) {
            const auto it = m_words.constFind(w);
            if (it != m_words.constEnd())
                out << *it;
            else if (make)
                out << *m_words.insert(w, int(m_words.size()));
            else
                out << -1;
        }
        return out;
    }
    static int common(const QVector<int> &a, const QVector<int> &b) // the longest common subsequence
    {
        QVector<int> row(b.size() + 1, 0);
        for (const int x : a) {
            int corner = 0;
            for (int j = 0; j < b.size(); ++j) {
                const int up = row[j + 1];
                row[j + 1] = x == b.at(j) ? corner + 1 : qMax(up, row[j]);
                corner = up;
            }
        }
        return row.last();
    }
    QHash<QString, int> m_words;
    QHash<quint64, QVector<int>> m_grams;
    QList<QVector<int>> m_all;
};

// where files are read from: a folder, or the ZIP file of a backup in memory
class Tree
{
public:
    virtual ~Tree() = default;
    virtual QStringList files() const = 0;
    virtual bool read(const QString &name, QByteArray *data, QString *why) const = 0;
    virtual QDateTime changed(const QString &) const { return QDateTime(); }
};

class Folder : public Tree
{
public:
    explicit Folder(const QString &dir) : m_dir(QDir::cleanPath(dir)) {}
    QStringList files() const override
    {
        QStringList l;
        QDirIterator it(m_dir, QDir::Files | QDir::Hidden | QDir::System | QDir::NoSymLinks, QDirIterator::Subdirectories);
        while (it.hasNext())
            l << relativeTo(m_dir, it.next());
        l.sort();
        return l;
    }
    bool read(const QString &name, QByteArray *data, QString *why) const override
    {
        QFile f(QDir(m_dir).filePath(name));
        if (!f.open(QIODevice::ReadOnly)) {
            *why = f.errorString();
            return false;
        }
        *data = f.readAll();
        if (f.error() != QFileDevice::NoError || data->size() != f.size()) {
            *why = f.error() != QFileDevice::NoError ? f.errorString() : say(QT_TRANSLATE_NOOP("qb::projectcheck", "It could not be read to its end."));
            return false;
        }
        return true;
    }
    QDateTime changed(const QString &name) const override { return QFileInfo(QDir(m_dir).filePath(name)).lastModified(); }

private:
    QString m_dir;
};

class Zipped : public Tree
{
public:
    // top: the project's folder in it
    Zipped(std::shared_ptr<ZipReader> zip, const QString &top) : m_zip(std::move(zip)), m_top(top) {}
    QStringList files() const override
    {
        QStringList l;
        for (const QString &n : m_zip->fileNames())
            if (n.startsWith(m_top) && !n.endsWith(QLatin1Char('/')))
                l << n.mid(m_top.size());
        l.sort();
        return l;
    }
    bool read(const QString &name, QByteArray *data, QString *why) const override
    {
        bool ok = false;
        *data = m_zip->fileData(m_top + name, &ok);
        if (!ok)
            *why = say(QT_TRANSLATE_NOOP("qb::projectcheck", "It is damaged."));
        return ok;
    }

private:
    std::shared_ptr<ZipReader> m_zip;
    QString m_top;
};

struct Unit { // one version of one text, and what of it the project does not have
    What what = What::Text;
    QString id, title;
    From from = From::Backup;
    QString copy;
    QDateTime when;
    bool dated = false;       // the time says when it was in the project, not when the copy was made
    QVector<int> sentences;   // of the look's list, in their order
    QVector<bool> together;   // it stands directly behind the one before it
    QVector<bool> line;       // ... in a line of its own
};

// One name for one place: the same folder can be written with a short name, in other capital letters, through a link, or by the letter of a mapped drive
QString place(const QString &path)
{
    const QFileInfo fi(path);
    const QString real = pathsafety::realPath(path);
    return real.isEmpty() ? QDir::cleanPath(fi.absoluteFilePath()) : real;
}

class Looker
{
public:
    Looker(const Options &o, const Progress &p) : m_o(o), m_progress(p) {}
    Result run();
    bool isWhole(const QString &backup, QString *why);

private:
    bool go(Step step, int done, int total, const QString &what)
    {
        if (m_progress && !m_progress(step, done, total, what))
            m_r.stopped = true;
        return !m_r.stopped;
    }
    bool open(QByteArray &data, QString *why, crypto::Error *kind = nullptr) const;
    void project();
    void ownCopies(); // snapshots and other old copies in the project's folder
    void collectCopies();
    void otherCopies();
    void addFolder(const QString &folder, bool deep);
    bool isTheProject(const QString &dir) const;
    void addBackup(const QString &file, const QString &folder);
    void compareCopy(Copy &c);
    std::shared_ptr<Tree> treeOf(Copy &c, QString *index);
    void compareTree(const Tree &t, Copy &c);
    int compareFile(const Role &role, const QString &rel, const QByteArray &raw, From from, const QString &copy, const QDateTime &when, bool *failed = nullptr);
    bool sameProject(const QByteArray &index) const;
    void areaOf(Area a, const QString &rel, qint64 bytes, bool thing);
    void moveTo(Area a, Area from, const QString &rel, qint64 bytes);
    void collection(const QString &rel, const QByteArray &data);
    void lost(const Role &r, const QByteArray &raw, const QByteArray &plain, const QString &name, const QString &copy, const QDateTime &when);
    void putAside(const QString &place);
    void finish();

    const Options &m_o;
    Progress m_progress;
    Result m_r;

    QStringList m_files; // of the project's folder
    QHash<QString, qint64> m_sizes;
    QHash<QString, QString> m_types, m_titles; // the project's documents
    QHash<QString, QPair<QDateTime, QString>> m_oldTitles; // ... and those that only old copies have
    QSet<QString> m_trash;
    QString m_draft;
    QSet<QString> m_now, m_snap;   // the sentences of the project, and of its snapshots
    QSet<QString> m_kept;          // ... of its collection "Old Passages"
    QHash<QString, QDateTime> m_dropped; // ... and what the writer deleted there (oldpassages::markOf)
    QSet<QByteArray> m_nowRaw;     // the project's texts, as the files are
    QSet<QByteArray> m_fileHashes; // pictures and files of the project: as the files are, and decrypted
    Similar m_similar;
    QHash<QString, int> m_known;   // a sentence that the project does not have -> its place in the list
    QStringList m_sentences;
    QList<Unit> m_units;
    QHash<QByteArray, QList<int>> m_seen; // a version of a text that was read before -> its units (none: nothing in it is missing)
    QHash<QByteArray, int> m_lost;        // a picture or a file that the project does not have -> its place in lostFiles; -1: it has it
    QSet<QString> m_byThemselves;         // backups and folders that were found already
    QSet<QString> m_otherIds;             // the IDs in the names of other projects' backups
};

bool Looker::open(QByteArray &data, QString *why, crypto::Error *kind) const
{
    if (!vault::isSealedData(data))
        return true;
    crypto::Error e = crypto::Error::NoSecretKey;
    QByteArray plain;
    {
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        plain = crypto::KeyRing::device().decrypt(data, &e, kLargest);
    }
    for (const auto &ring : m_o.rings) {
        if (e == crypto::Error::None)
            break;
        crypto::Error other = crypto::Error::None;
        plain = ring->decrypt(data, &other, kLargest);
        if (other == crypto::Error::None)
            e = other;
    }
    if (kind)
        *kind = e;
    if (e != crypto::Error::None) {
        *why = crypto::errorText(e);
        return false;
    }
    data = plain;
    return true;
}

void Looker::areaOf(Area a, const QString &rel, qint64 bytes, bool thing)
{
    auto it = std::find_if(m_r.areas.begin(), m_r.areas.end(), [a](const AreaSum &s) { return s.area == a; });
    if (it == m_r.areas.end()) {
        AreaSum s;
        s.area = a;
        m_r.areas << s;
        it = m_r.areas.end() - 1;
    }
    ++it->files;
    it->bytes += bytes;
    it->things += thing ? 1 : 0;
    it->list << rel;
}

void Looker::moveTo(Area a, Area from, const QString &rel, qint64 bytes)
{
    const auto it = std::find_if(m_r.areas.begin(), m_r.areas.end(), [from](const AreaSum &s) { return s.area == from; });
    if (it == m_r.areas.end() || !it->list.removeOne(rel))
        return;
    --it->files;
    --it->things;
    it->bytes -= bytes;
    if (it->files == 0)
        m_r.areas.erase(it);
    areaOf(a, rel, bytes, true);
}

void Looker::collection(const QString &rel, const QByteArray &data)
{
    oldpassages::Content c;
    QString why;
    if (!oldpassages::parse(data, &c, &why))
        m_r.problems << Problem{Problem::Unreadable, rel, QString(), why};
    for (Finding f : std::as_const(c.entries)) {
        f.file = rel;
        for (const Passage &p : std::as_const(f.passages))
            for (const QString &s : p.sentences)
                m_kept << compared(s);
        m_r.kept << f;
    }
    for (auto it = c.dropped.cbegin(); it != c.dropped.cend(); ++it)
        if (it.value() > m_dropped.value(it.key()))
            m_dropped.insert(it.key(), it.value());
}

// the names of pictures that a text or an object names
void namesOfPictures(const QByteArray &data, QSet<QString> &out)
{
    static const QRegularExpression name(QStringLiteral("([^\\s/\\\\\"'()<>{}\\[\\]=:;,|]+\\.(?:png|jpe?g|gif|bmp|webp|svg|tiff?|ico|heic|avif))"), QRegularExpression::CaseInsensitiveOption);
    auto it = name.globalMatch(QString::fromUtf8(data));
    while (it.hasNext()) {
        const QString n = it.next().captured(1);
        out << n.toLower() << QUrl::fromPercentEncoding(n.toUtf8()).toLower();
    }
}

bool isAutomaticTitle(const QString &title)
{
    // the titles that the program gives by itself, in English and in the language it speaks now. Any other one counts as the writer's own
    static const QList<QPair<const char *, const char *>> own{
        {"qb::MainWindow", "Snapshot"}, {"qb::MainWindow", "Saved"}, {"qb::MainWindow", "Before default formatting"}, {"qb::Inspector", "Before rolling back"}, {"qb::MainWindow", "Before taking over a recovery draft"}};
    if (title.trimmed().isEmpty())
        return true;
    for (const auto &[context, text] : own)
        if (title == QLatin1String(text) || title == QCoreApplication::translate(context, text))
            return true;
    return title.startsWith(QLatin1String("before a takeover by "));
}

void Looker::project()
{
    const Folder tree(m_o.folder);
    m_files = tree.files();
    QHash<QString, QByteArray> index;
    QString indexFile;
    QSet<QString> pictures, families;
    QHash<QString, QStringList> withText; // document -> its text files
    QList<QPair<QString, Role>> later;
    int done = 0;
    for (const QString &rel : std::as_const(m_files)) {
        const QFileInfo fi(m_o.folder + QLatin1Char('/') + rel);
        m_sizes.insert(rel, fi.size());
        m_r.state.insert(rel, {fi.size(), fi.lastModified()});
    }
    // the project file first: it says what the documents are
    for (const QString &rel : std::as_const(m_files)) {
        const Role r = roleOf(rel);
        if (rel.contains(QLatin1Char('/')) || r.is != Role::Live)
            continue;
        QByteArray data;
        QString why;
        if (!tree.read(rel, &data, &why) || !open(data, &why)) {
            m_r.problems << Problem{Problem::Unreadable, rel, QString(), why};
            continue;
        }
        indexFile = rel;
        const QList<Piece> pieces = piecesAs(r, rel, data, &m_types);
        for (const Piece &p : pieces)
            if (p.what == What::Title)
                m_titles.insert(p.id, p.text);
        // what lies in the Trash
        QXmlStreamReader x(data);
        QStringList ids;
        int inTrash = 0;
        while (!x.atEnd()) {
            const auto t = x.readNext();
            if (t == QXmlStreamReader::StartElement && x.name() == QLatin1String("Item")) {
                const QString id = x.attributes().value(QLatin1String("id")).toString();
                const QString type = x.attributes().value(QLatin1String("type")).toString();
                const qint64 chars = x.attributes().value(QLatin1String("chars")).toLongLong();
                if (chars > 0 && (type == QLatin1String("Text") || type == QLatin1String("Folder")))
                    withText.insert(id, {});
                if (type == QLatin1String("Draft"))
                    m_draft = id;
                if (inTrash > 0)
                    m_trash.insert(id);
                if (inTrash > 0 || type == QLatin1String("Trash"))
                    ++inTrash;
                else
                    ++m_r.documents;
            } else if (t == QXmlStreamReader::EndElement && x.name() == QLatin1String("Item") && inTrash > 0) {
                --inTrash;
            }
        }
        if (x.hasError())
            m_r.problems << Problem{Problem::Unreadable, rel, QString(), x.errorString()};
        namesOfPictures(data, pictures);
        for (const QString &f : fontuse::familiesIn(rel, data))
            families << f.toLower();
    }
    if (indexFile.isEmpty()) {
        m_r.error = say(QT_TRANSLATE_NOOP("qb::projectcheck", "The project file could not be read."));
        return;
    }
    const QStringList files = m_files;
    QStringList pictureFiles, fontFiles, unlisted;
    struct CopyOfFile {
        Area area;
        QString rel;
        QByteArray raw, plain;
    };
    QList<CopyOfFile> copiesOfFiles;
    QHash<QString, QStringList> snapshots; // document -> its snapshots, oldest first
    for (const QString &rel : files) {
        if (!go(Step::Project, done++, int(files.size()), rel))
            return;
        Role r = roleOf(rel);
        const qint64 size = m_sizes.value(rel);
        m_r.bytes += size;
        ++m_r.files;
        if (r.area == Area::Texts || r.area == Area::Pictures || r.area == Area::Media) {
            const bool listed = r.id.isEmpty() || rel.startsWith(QLatin1String("objects/")) || r.id == QLatin1String("PROJECT") || m_types.contains(r.id);
            if (!listed && r.area == Area::Texts) {
                r.area = Area::Unlisted;
                if (r.what == What::Text)
                    m_r.problems << Problem{Problem::Unlisted, rel, QString(), QString(), false};
            } else if (m_trash.contains(r.id) && r.area != Area::Pictures) {
                r.area = Area::Trash;
            }
        }
        if (r.area == Area::Pictures) {
            pictureFiles << rel;
        } else if (r.area == Area::Fonts) {
            fontFiles << rel;
        } else if (r.area == Area::Layouts && QFileInfo(m_o.folder + QLatin1Char('/') + rel).lastModified().daysTo(m_o.now) > 365) {
            areaOf(Area::LayoutsOld, rel, size, true);
        } else if (r.area == Area::Objects && r.is == Role::Live) {
            // (below, when it was read)
        } else {
            areaOf(r.area, rel, size, r.is == Role::Live ? r.what == What::Text : true);
        }
        if (r.area == Area::Snapshots && r.is == Role::Snapshot)
            snapshots[r.id] << rel;
        if (r.is == Role::Live && withText.contains(r.id) && r.what == What::Text)
            withText[r.id] << rel;
        const bool needed = r.is == Role::Live || r.is == Role::Snapshot || r.is == Role::File || r.is == Role::Old || r.is == Role::Collected || rel.endsWith(QLatin1String("/index.json"));
        if (!needed) {
            if (r.area == Area::LiveSyncKept && baseName(rel) != QLatin1String("label.txt")) // (not a text that Live Sync put there: nobody read it, so it stays)
                moveTo(Area::KeptFiles, r.area, rel, size);
            continue;
        }
        QByteArray raw;
        QString why;
        const bool inUse = r.is != Role::Old && r.is != Role::Snapshot && r.area != Area::SyncCopies && r.area != Area::KeptAside;
        if (!tree.read(rel, &raw, &why)) {
            m_r.problems << Problem{Problem::Unreadable, rel, m_titles.value(r.id), why, inUse};
            continue;
        }
        QByteArray data = raw;
        if (!open(data, &why)) {
            m_r.problems << Problem{Problem::Unreadable, rel, m_titles.value(r.id), why, inUse};
            continue;
        }
        if (r.is == Role::File || (r.is == Role::Old && !isText(data))) {
            if (couldGo(r.area)) // (one that may go is no proof that the project has it: below)
                copiesOfFiles << CopyOfFile{r.area, rel, sha(raw), sha(data)};
            else
                m_fileHashes << sha(raw) << sha(data);
            continue;
        }
        if (r.is == Role::Collected && r.area == Area::Collection) {
            collection(rel, data);
            continue;
        }
        if (r.is == Role::Old || r.is == Role::Collected) { // (compared later, when all of the project was read)
            QString damage;
            if (rtf::looksLikeRtf(data) && !rtf::wellFormed(data, &damage))
                m_r.problems << Problem{Problem::Unreadable, rel, m_titles.value(r.id), damage, false};
            continue;
        }
        if (r.is == Role::Live || r.is == Role::Snapshot) {
            namesOfPictures(data, pictures);
            QString damage;
            if (rtf::looksLikeRtf(data) ? !rtf::wellFormed(data, &damage) : rel.endsWith(QLatin1String(".rtf")) && !data.isEmpty())
                m_r.problems << Problem{Problem::Unreadable, rel, m_titles.value(r.id), damage, inUse};
        }
        if (r.is == Role::Live) {
            for (const QString &f : fontuse::familiesIn(rel, data))
                families << f.toLower();
            m_nowRaw << sha(raw + r.id.toUtf8());
            const QList<Piece> pieces = piecesAs(r, rel, data, nullptr);
            bool empty = true;
            for (const Piece &p : pieces) {
                if (p.what == What::Object && !p.title.isEmpty())
                    m_titles.insert(p.id, p.title);
                for (const QString &s : sentencesOf(p.text)) {
                    const QString c = compared(s);
                    if (c.isEmpty())
                        continue;
                    empty = false;
                    const int words = int(wordsOf(c).size());
                    if (r.area == Area::Texts && p.what == What::Text)
                        m_r.words += words;
                    if (!m_now.contains(c)) {
                        m_now.insert(c);
                        m_similar.add(c);
                    }
                }
            }
            if (r.area == Area::Objects)
                areaOf(empty ? Area::ObjectsEmpty : Area::Objects, rel, size, r.id != QLatin1String("schema"));
        }
    }
    // pictures, PDFs, and other files among the old copies: those that the project has elsewhere as well may go, the others stay
    for (const CopyOfFile &c : std::as_const(copiesOfFiles))
        if (!m_fileHashes.contains(c.raw) && !m_fileHashes.contains(c.plain)) {
            moveTo(Area::KeptFiles, c.area, c.rel, m_sizes.value(c.rel));
            m_fileHashes << c.raw << c.plain;
        }
    // documents whose text is not there
    for (auto it = withText.cbegin(); it != withText.cend(); ++it)
        if (it.value().isEmpty())
            m_r.problems << Problem{Problem::TextMissing, QStringLiteral("content/") + it.key(), m_titles.value(it.key()), QString()};
    // pictures that nothing names
    QStringList doubtful;
    for (const QString &rel : std::as_const(pictureFiles)) {
        const QString n = baseName(rel).toLower();
        if (pictures.contains(n))
            areaOf(Area::Pictures, rel, m_sizes.value(rel), true);
        else
            doubtful << rel;
    }
    if (!doubtful.isEmpty()) { // (a name with a space in it, or written in another way: looked for once more, in every text)
        QStringList texts;
        for (const QString &rel : files)
            if (const Role r = roleOf(rel); r.is == Role::Live || r.is == Role::Snapshot)
                texts << rel;
        QSet<QString> found;
        for (const QString &rel : std::as_const(texts)) {
            QByteArray data;
            QString why;
            if (!tree.read(rel, &data, &why) || !open(data, &why)) {
                found = QSet<QString>(doubtful.begin(), doubtful.end()); // (a text that cannot be read may name any of them)
                break;
            }
            for (const QString &d : std::as_const(doubtful)) {
                const QString n = baseName(d);
                if (!found.contains(d) && (data.contains(n.toUtf8()) || data.contains(QUrl::toPercentEncoding(n)) || data.contains(n.section(QLatin1Char('.'), 0, -2).toUtf8())))
                    found << d;
            }
        }
        for (const QString &d : std::as_const(doubtful))
            areaOf(found.contains(d) ? Area::Pictures : Area::PicturesUnused, d, m_sizes.value(d), true);
    }
    // fonts that no text names
    for (const QString &rel : std::as_const(fontFiles)) {
        QByteArray data;
        QString why;
        bool used = true;
        if (tree.read(rel, &data, &why) && open(data, &why)) {
            if (const fontfile::Info info = fontfile::inspect(data); info.ok) {
                used = false;
                for (const fontfile::Face &f : info.faces)
                    for (const QString &name : f.families)
                        for (const QString &named : std::as_const(families)) // (a design of a family can be named as a family of its own)
                            used = used || named.startsWith(name.toLower()) || name.toLower().startsWith(named);
            }
        }
        areaOf(used ? Area::Fonts : Area::FontsUnused, rel, m_sizes.value(rel), true);
    }
    // snapshots that a thinning would take
    for (auto it = snapshots.cbegin(); it != snapshots.cend(); ++it) {
        m_r.snapshots += int(it.value().size());
        QByteArray data;
        QString why;
        QJsonObject titles;
        const QString list = QStringLiteral("snapshots/") + it.key() + QStringLiteral("/index.json");
        if (m_sizes.contains(list) && tree.read(list, &data, &why) && open(data, &why))
            titles = QJsonDocument::fromJson(data).object();
        for (const QString &rel : it.value())
            m_r.snapshotTitles.insert(rel, titles.value(baseName(rel)).toString());
        for (int i = 0; i < it.value().size() - kKeptSnapshots; ++i) {
            const QString rel = it.value().at(i);
            if (!isAutomaticTitle(titles.value(baseName(rel)).toString()))
                continue;
            m_r.thin << rel;
            ++m_r.thinSnapshots;
            m_r.thinBytes += m_sizes.value(rel);
        }
    }
    std::sort(m_r.areas.begin(), m_r.areas.end(), [](const AreaSum &a, const AreaSum &b) { return int(a.area) < int(b.area); });
    for (const char *unfinished : {"settings/journal.json"})
        if (m_sizes.contains(QLatin1String(unfinished)))
            m_r.problems << Problem{Problem::Unfinished, QLatin1String(unfinished), QString(), QString(), false};
}

// Compares one file of an old copy. How many of its sentences the project does not have
int Looker::compareFile(const Role &role, const QString &rel, const QByteArray &raw, From from, const QString &copy, const QDateTime &when, bool *failed)
{
    const QByteArray key = sha(raw + role.id.toUtf8());
    if (m_nowRaw.contains(key))
        return 0;
    const auto count = [this](const QList<int> &units) {
        int n = 0;
        for (const int u : units)
            n += int(m_units.at(u).sentences.size());
        return n;
    };
    if (const auto it = m_seen.constFind(key); it != m_seen.constEnd()) {
        for (const int u : *it)
            if (Unit &unit = m_units[u]; !unit.dated && when > unit.when) {
                unit.when = when;
                unit.from = from;
                unit.copy = copy;
            }
        return count(*it);
    }
    QByteArray data = raw;
    QString why;
    if (!open(data, &why)) {
        if (failed)
            *failed = true;
        return 0;
    }
    if (role.is == Role::Old && !isText(data)) { // (a PDF or a recording among the old copies)
        lost(role, raw, data, baseName(rel), copy, when);
        return 0;
    }
    QList<int> made;
    QHash<QString, QString> types;
    const QList<Piece> pieces = piecesAs(role, rel, data, &types);
    for (const Piece &p : pieces) {
        if ((p.what == What::Title || p.what == What::Object) && !p.id.isEmpty() && !p.title.isEmpty() && !m_titles.contains(p.id))
            if (QPair<QDateTime, QString> &t = m_oldTitles[p.id]; !t.first.isValid() || when > t.first)
                t = {when, p.title};
        Unit u;
        bool gap = true, line = false;
        for (const QString &s : p.cut.isEmpty() ? sentencesOf(p.text) : p.cut) {
            const QString c = compared(s);
            if (c.isEmpty()) {
                line = line || s.contains(QLatin1Char('\n'));
                continue;
            }
            const bool own = line || s.startsWith(QLatin1Char('\n'));
            line = s.lastIndexOf(QLatin1Char('\n')) > 0;
            if (m_now.contains(c) || m_kept.contains(c)) {
                gap = true;
                continue;
            }
            auto it = m_known.constFind(c);
            if (it == m_known.constEnd()) {
                it = m_known.insert(c, int(m_sentences.size()));
                m_sentences << s;
            }
            u.sentences << *it;
            u.together << !gap;
            u.line << own;
            gap = false;
        }
        if (u.sentences.isEmpty())
            continue;
        u.what = p.what;
        u.id = p.id;
        u.title = p.title;
        u.from = from;
        u.copy = copy;
        u.dated = p.when.isValid();
        u.when = u.dated ? p.when : when;
        made << int(m_units.size());
        m_units << u;
    }
    m_seen.insert(key, made);
    return count(made);
}

void Looker::ownCopies()
{
    const Folder tree(m_o.folder);
    int n = 0;
    for (const QString &rel : std::as_const(m_files)) {
        const Role r = roleOf(rel);
        if (r.is != Role::Snapshot && r.is != Role::Old && (r.is != Role::Collected || r.area == Area::Collection))
            continue;
        if (++n % 20 == 0 && !go(Step::Compare, 0, 0, rel))
            return;
        QByteArray raw;
        QString why;
        if (!tree.read(rel, &raw, &why))
            continue; // (said already)
        QDateTime when = timeIn(baseName(rel));
        if (r.area == Area::LiveSyncKept)
            when = QDateTime::fromMSecsSinceEpoch(rel.section(QLatin1Char('/'), -2, -2).section(QLatin1Char('-'), 0, 0).toLongLong());
        if (!when.isValid())
            when = tree.changed(rel);
        if (r.is == Role::Snapshot) {
            QByteArray data = raw;
            if (!open(data, &why))
                continue;
            for (const Piece &p : piecesAs(r, rel, data, nullptr))
                for (const QString &s : sentencesOf(p.text))
                    if (const QString c = compared(s); !c.isEmpty())
                        m_snap.insert(c);
        }
        compareFile(r, rel, raw, r.from, rel, when);
    }
}

// ---- the copies outside the project's folder

bool isBackupFile(const QString &name)
{
    return name.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive) || name.endsWith(QLatin1String(".zip.gpg"), Qt::CaseInsensitive);
}

void Looker::addBackup(const QString &file, const QString &folder)
{
    const QFileInfo fi(file);
    const QString path = QDir::cleanPath(fi.absoluteFilePath()), where = place(path);
    if (!fi.isFile() || m_byThemselves.contains(where) || m_r.copies.size() >= kMostCopies)
        return;
    m_byThemselves << where;
    Copy c;
    c.path = path;
    c.folder = folder;
    c.bytes = fi.size();
    c.changed = fi.lastModified();
    const QString name = fi.fileName();
    c.when = timeIn(name);
    if (!c.when.isValid())
        c.when = fi.lastModified();
    c.incomplete = name.contains(QLatin1String("(incomplete"));
    c.synced = !originalOf(name).isEmpty();
    static const QRegularExpression device(QStringLiteral(" @([0-9A-Z]{4})[ .]"));
    c.device = device.match(name).captured(1);
    c.otherDevice = !c.device.isEmpty() && c.device != m_o.deviceCode;
    m_r.copies << c;
}

QString indexIn(const QString &folder)
{
    const QStringList l = QDir(folder).entryList({QStringLiteral("*.qbx")}, QDir::Files | QDir::Hidden, QDir::Name);
    for (const QString &n : l)
        if (originalOf(n).isEmpty())
            return QDir(folder).filePath(n);
    return QString();
}

// The open project itself, also when the folder has another name here (a network folder that is reached in two ways)
bool Looker::isTheProject(const QString &dir) const
{
    if (place(dir) == place(m_o.folder))
        return true;
    const auto bytes = [](const QString &file) {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    const auto run = [&](const QString &folder) { // which run of the program has it open
        for (const QByteArray &l : bytes(folder + QLatin1String("/settings/lock")).split('\n'))
            if (l.startsWith("instance="))
                return l;
        return QByteArray();
    };
    const QByteArray here = run(m_o.folder);
    return !here.isEmpty() && run(dir) == here && bytes(indexIn(dir)) == bytes(indexIn(m_o.folder));
}

void Looker::addFolder(const QString &folder, bool deep)
{
    const QString start = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
    QList<QPair<QString, int>> todo{{start, 0}};
    for (int n = 0; !todo.isEmpty() && n < kMostFolders; ++n) {
        const auto [dir, depth] = todo.takeFirst();
        if (!go(Step::Copies, 0, 0, dir))
            return;
        if (!indexIn(dir).isEmpty()) {
            const QString where = place(dir);
            if (m_byThemselves.contains(where) || isTheProject(dir))
                continue;
            m_byThemselves << where;
            Copy c;
            c.path = dir;
            c.folder = start;
            c.backup = false;
            QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::System | QDir::NoSymLinks, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                it.next();
                c.bytes += it.fileInfo().size();
            }
            c.when = QFileInfo(indexIn(dir)).lastModified();
            m_r.copies << c;
            continue;
        }
        if (isAsideFolder(dir.section(QLatin1Char('/'), -1))) // (what a cleanup put aside is no backup any more)
            continue;
        if (dir.section(QLatin1Char('/'), -1).startsWith(QLatin1String("Quillbinder fonts #"))) { // the fonts beside the backups (0.114.0)
            if (dir.endsWith(QLatin1Char('#') + m_o.projectId)) {
                QDirIterator it(dir, QDir::Files);
                while (it.hasNext()) {
                    it.next();
                    m_r.backupFontFolders += it.fileInfo().size();
                }
            }
            continue;
        }
        const QFileInfoList in = QDir(dir).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
        for (const QFileInfo &e : in) {
            if (e.isDir()) {
                if (deep && depth < kDown)
                    todo << qMakePair(e.absoluteFilePath(), depth + 1);
            } else if (isBackupFile(e.fileName())) {
                addBackup(e.absoluteFilePath(), start);
            }
        }
    }
}

void Looker::collectCopies()
{
    if (!m_o.backupFolder.isEmpty())
        addFolder(m_o.backupFolder, false);
    const QString waiting = place(backup::workDirectory()) + QLatin1Char('/');
    for (const QString &b : m_o.backups) {
        const qsizetype before = m_r.copies.size();
        addBackup(b, QFileInfo(b).absolutePath());
        if (m_r.copies.size() > before)
            m_r.copies.last().waiting = place(b).startsWith(waiting);
    }
    for (const QString &o : m_o.others) {
        if (QFileInfo(o).isFile())
            addBackup(o, QFileInfo(o).absolutePath());
        else
            addFolder(o, true);
    }
    // other folders with this project beside it
    const QString at = QFileInfo(QDir::cleanPath(QFileInfo(m_o.folder).absoluteFilePath())).absolutePath();
    for (const QFileInfo &e : QDir(at).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name))
        if (!m_r.stopped && !indexIn(e.absoluteFilePath()).isEmpty())
            addFolder(e.absoluteFilePath(), false);
    std::stable_sort(m_r.copies.begin(), m_r.copies.end(), [](const Copy &a, const Copy &b) { return a.when > b.when; });
}

// The same project: its Draft has the same id, and most of the smaller one's documents are in the other one (projects made from one template have the same
// Draft, and nothing else in common)
bool Looker::sameProject(const QByteArray &index) const
{
    QXmlStreamReader x(index);
    QString draft;
    int all = 0, both = 0;
    while (!x.atEnd()) {
        if (x.readNext() != QXmlStreamReader::StartElement || x.name() != QLatin1String("Item"))
            continue;
        const QXmlStreamAttributes a = x.attributes();
        const QString id = a.value(QLatin1String("id")).toString();
        if (a.value(QLatin1String("type")) == QLatin1String("Draft"))
            draft = id;
        ++all;
        both += m_types.contains(id) ? 1 : 0;
    }
    return !draft.isEmpty() && draft == m_draft && 2 * both >= qMin(all, int(m_types.size()));
}

std::shared_ptr<Tree> Looker::treeOf(Copy &c, QString *index)
{
    if (!c.backup) {
        *index = QFileInfo(indexIn(c.path)).fileName();
        return std::make_shared<Folder>(c.path);
    }
    const auto no = [&](Copy::State s, const QString &why) {
        c.state = s;
        c.reason = why;
        return std::shared_ptr<Tree>();
    };
    const auto unlocked = [&](const QStringList &keyIds) { return !m_o.unlock || keyIds.isEmpty() || m_o.unlock(keyIds) || !m_o.rings.isEmpty(); };
    // read at once and closed again: a backup that lies open could be neither renamed nor deleted by another program (Windows), and a drive may go away
    std::shared_ptr<ZipReader> zip;
    QByteArray data;
    const sysmem::Figures ram = sysmem::ram();
    const bool small = c.bytes <= kReadWhole && (!ram.valid() || 4 * c.bytes < ram.available);
    const backup::Locked locked = backup::lockedBackup(c.path);
    const bool gpg = c.path.endsWith(QLatin1String(".gpg"), Qt::CaseInsensitive);
    c.encrypted = locked.is || gpg;
    if (c.encrypted && (c.bytes > kLargest || (ram.valid() && 3 * c.bytes > ram.available)))
        return no(Copy::TooLarge, say(QT_TRANSLATE_NOOP("qb::projectcheck", "It is too large to be decrypted in memory. Help > Encryption of Projects can make a decrypted copy of it, and that copy can be looked at.")));
    if (small || gpg) {
        QFile f(c.path);
        if (!f.open(QIODevice::ReadOnly))
            return no(Copy::Damaged, f.errorString());
        // (in parts: over a slow network the button Stop works meanwhile)
        data.reserve(f.size());
        for (QByteArray part = f.read(kPart); !part.isEmpty(); part = f.read(kPart)) {
            data += part;
            if (!go(Step::Compare, -1, 0, c.path))
                return std::shared_ptr<Tree>();
        }
        if (f.error() != QFileDevice::NoError || data.size() != f.size())
            return no(Copy::Damaged, f.error() != QFileDevice::NoError ? f.errorString() : say(QT_TRANSLATE_NOOP("qb::projectcheck", "It could not be read to its end.")));
    }
    if (locked.is) {
        bool ok = false;
        data = (small ? ZipReader(data) : ZipReader(c.path)).fileData(crypto::projectkeys::lockedBackupName(), &ok);
        if (!ok)
            return no(Copy::Damaged, say(QT_TRANSLATE_NOOP("qb::projectcheck", "It is damaged.")));
    }
    if (c.encrypted) {
        unlocked(locked.is ? locked.keyIds : crypto::messageKeyIdsIn(data.left(16 * 1024)));
        QString why;
        crypto::Error kind = crypto::Error::None;
        if (!open(data, &why, &kind))
            return no(kind == crypto::Error::Damaged ? Copy::Damaged : Copy::NoKey, why);
    }
    zip = c.encrypted || small ? std::make_shared<ZipReader>(data) : std::make_shared<ZipReader>(c.path);
    if (!zip->isValid())
        return no(Copy::Damaged, zip->errorString());
    QString top;
    for (const QString &n : zip->fileNames()) {
        // (the project's folder, or beside a .scriv the working copy: "<title> - working copy of Quillbinder/<name>/")
        const int depth = int(n.count(QLatin1Char('/')));
        if ((depth == 1 || depth == 2) && n.endsWith(QLatin1String(".qbx"), Qt::CaseInsensitive) && originalOf(baseName(n)).isEmpty() && (top.isEmpty() || depth < top.count(QLatin1Char('/')))) {
            top = n.left(n.size() - baseName(n).size());
            *index = baseName(n);
        }
    }
    if (top.isEmpty())
        return no(Copy::NoProject, say(QT_TRANSLATE_NOOP("qb::projectcheck", "There is no Quillbinder project in it.")));
    return std::make_shared<Zipped>(zip, top);
}

void Looker::compareCopy(Copy &c)
{
    // whose backup it is, as far as its name says: "<title> #K7T2M bak 2026-12-30 15-35-02 @AB3D.zip"
    static const QRegularExpression named(QStringLiteral("^(.*?)(?: #([0-9A-Z]{5}))? bak \\d{4}-"));
    const QRegularExpressionMatch m = named.match(QFileInfo(c.path).fileName());
    const QString id = m.captured(2);
    const bool byName = m.hasMatch() && id == m_o.projectId;
    if (c.backup && !byName && m_otherIds.contains(id)) {
        c.state = Copy::Other;
        return;
    }
    QString index;
    const std::shared_ptr<Tree> tree = treeOf(c, &index);
    if (m_r.stopped)
        return;
    if (!tree) {
        // (nobody can say whose it is before it is open: a project can have had another ID, for example on a device that joined it)
        c.otherId = c.backup && !byName && !id.isEmpty();
        return;
    }
    QByteArray data;
    QString why;
    crypto::Error kind = crypto::Error::None;
    if (!tree->read(index, &data, &why)) {
        c.state = Copy::Damaged;
        c.reason = why;
        return;
    }
    if (vault::isSealedData(data)) {
        c.encrypted = true;
        if (m_o.unlock)
            m_o.unlock(crypto::messageKeyIdsIn(data.left(16 * 1024)));
    }
    if (!open(data, &why, &kind)) {
        c.state = kind == crypto::Error::Damaged ? Copy::Damaged : Copy::NoKey;
        c.otherId = !c.backup || (!byName && !id.isEmpty());
        c.reason = why;
        return;
    }
    if (!sameProject(data)) {
        c.state = Copy::Other;
        if (c.backup && !byName && !id.isEmpty())
            m_otherIds << id; // (one ID is one project: its other backups need not be read)
        return;
    }
    c.ofOld = c.backup && !c.synced && (!byName || m.captured(1) + QStringLiteral(" #") + id != m_o.nameStart);
    compareTree(*tree, c);
}

void Looker::compareTree(const Tree &t, Copy &c)
{
    c.state = Copy::Compared;
    c.fontBytes = 0;
    const From from = c.backup ? From::Backup : From::ProjectCopy;
    int failed = 0, texts = 0, named = 0; // texts that were recognized, and files that are called like one
    const QStringList files = t.files();
    int n = 0;
    for (const QString &rel : files) {
        if (++n % 50 == 0 && !go(Step::Compare, -1, 0, c.path))
            return;
        const Role r = roleOf(rel);
        const QString is = baseName(rel).section(QLatin1Char('.'), 0, 0);
        named += is == QLatin1String("text") || is == QLatin1String("notes") ? 1 : 0;
        if (r.area == Area::Fonts) {
            QByteArray raw;
            QString why;
            if (t.read(rel, &raw, &why))
                c.fontBytes += raw.size();
            continue;
        }
        if (r.is == Role::Nothing)
            continue;
        QByteArray raw;
        QString why;
        if (!t.read(rel, &raw, &why)) {
            ++failed;
            c.reason = why;
            continue;
        }
        QDateTime when = r.is == Role::Snapshot || r.is == Role::Old ? timeIn(baseName(rel)) : QDateTime();
        if (!when.isValid())
            when = c.when;
        if (r.is == Role::File) {
            QByteArray plain = raw;
            if (!m_fileHashes.contains(sha(raw)) && !m_lost.contains(sha(raw)) && !open(plain, &why)) {
                ++failed;
                c.reason = why;
                continue;
            }
            lost(r, raw, plain, baseName(rel), c.path, when);
            continue;
        }
        bool bad = false;
        ++c.texts;
        texts += r.area == Area::Texts || r.area == Area::Trash ? 1 : 0;
        c.differing += compareFile(r, rel, raw, from, c.path, when, &bad);
        failed += bad ? 1 : 0;
    }
    if (failed > 0) {
        c.state = Copy::Damaged;
        c.reason = say(QT_TRANSLATE_NOOP("qb::projectcheck", "%1 of its files could not be read. The others were compared.")).arg(failed);
    } else if (texts == 0 && named > 0) { // (a second lock: a copy in which nothing was compared never counts as compared)
        c.state = Copy::Damaged;
        c.reason = say(QT_TRANSLATE_NOOP("qb::projectcheck", "None of its texts was recognized."));
    } else {
        c.reason.clear();
    }
}

// A picture or another file of an old copy: whether the project has it (raw: as the file is; plain: decrypted)
void Looker::lost(const Role &r, const QByteArray &raw, const QByteArray &plain, const QString &name, const QString &copy, const QDateTime &when)
{
    const QByteArray key = sha(raw);
    if (m_fileHashes.contains(key))
        return;
    int at = m_lost.value(key, -2);
    if (at == -2) {
        const QByteArray inside = sha(plain);
        at = m_fileHashes.contains(inside) ? -1 : m_lost.value(inside, -2);
        if (at == -2) {
            LostFile f;
            f.name = name;
            f.id = r.id;
            f.bytes = plain.size();
            at = int(m_r.lostFiles.size());
            m_r.lostFiles << f;
            m_lost.insert(inside, at);
        }
        m_lost.insert(key, at);
    }
    if (at < 0)
        return;
    LostFile &f = m_r.lostFiles[at];
    if (!f.copies.contains(copy))
        f.copies << copy;
    if (!f.when.isValid() || when > f.when) {
        f.when = when;
        f.copy = copy;
    }
}

// What a cleanup put aside: "project/<its place in the project's folder>" and "backups/<its place below the folder>"
void Looker::putAside(const QString &where)
{
    const Folder tree(where + QLatin1String("/project"));
    m_r.aside << where;
    for (const QString &rel : tree.files()) {
        if (!go(Step::Compare, -1, 0, rel))
            return;
        ++m_r.asideFiles;
        const Role r = roleOf(rel);
        QByteArray raw;
        QString why;
        if (!tree.read(rel, &raw, &why)) {
            m_r.asideUnread << rel;
            continue;
        }
        QDateTime when = r.area == Area::LiveSyncKept ? QDateTime::fromMSecsSinceEpoch(rel.section(QLatin1Char('/'), -2, -2).section(QLatin1Char('-'), 0, 0).toLongLong()) : timeIn(baseName(rel));
        if (!when.isValid())
            when = tree.changed(rel);
        QByteArray plain = raw;
        if (!open(plain, &why)) {
            m_r.asideUnread << rel;
        } else if (r.is == Role::File) {
            lost(r, raw, plain, baseName(rel), where, when);
        } else if (r.is != Role::Nothing) {
            bool bad = false;
            compareFile(r, rel, raw, r.from, where, when, &bad);
            if (bad)
                m_r.asideUnread << rel;
        }
    }
    const QString backups = where + QLatin1String("/backups");
    QDirIterator it(backups, QDir::Files | QDir::Hidden | QDir::System | QDir::NoSymLinks, QDirIterator::Subdirectories);
    QStringList l;
    while (it.hasNext())
        l << it.next();
    l.sort();
    for (const QString &f : std::as_const(l)) {
        const qsizetype before = m_r.copies.size();
        addBackup(f, where);
        if (m_r.copies.size() > before)
            m_r.copies.last().aside = true;
        else
            m_r.asideUnread << relativeTo(backups, f); // (the same file under another name, or more copies than are looked at)
    }
}

void Looker::otherCopies()
{
    collectCopies();
    for (const QString &a : m_o.aside)
        putAside(a);
    for (int i = 0; i < m_r.copies.size() && !m_r.stopped; ++i) {
        if (!go(Step::Compare, i, int(m_r.copies.size()), m_r.copies.at(i).path))
            return;
        compareCopy(m_r.copies[i]);
    }
    // what the rule would keep, for each folder on its own
    QHash<QString, QList<int>> folders;
    for (int i = 0; i < m_r.copies.size(); ++i)
        if (const Copy &c = m_r.copies.at(i); c.backup && !c.aside && !c.waiting && c.state == Copy::Compared && !c.incomplete && !c.synced)
            folders[c.folder] << i;
    for (const QList<int> &l : std::as_const(folders)) {
        QList<QDateTime> when;
        for (const int i : l)
            when << m_r.copies.at(i).when;
        const QList<bool> stays = keptByRule(when, m_o.now.date());
        for (int k = 0; k < l.size(); ++k)
            m_r.copies[l.at(k)].rule = stays.at(k) ? Copy::Stays : Copy::CouldGo;
    }
    for (Copy &c : m_r.copies)
        if (c.state == Copy::Compared && c.rule == Copy::Unread)
            c.rule = c.backup && !c.aside && !c.waiting ? Copy::CouldGo : Copy::Stays; // (a sync program's copy, an incomplete backup: all of it was compared. A folder may be a project that somebody works in)
}

void Looker::finish()
{
    // the newest version that has a sentence keeps it: "it was in the project then"
    std::stable_sort(m_units.begin(), m_units.end(), [](const Unit &a, const Unit &b) { return a.when > b.when; });
    QVector<bool> told(m_sentences.size(), false);
    QHash<QString, QString> byTitle;
    for (auto it = m_titles.cbegin(); it != m_titles.cend(); ++it)
        byTitle.insert(it.value(), byTitle.contains(it.value()) ? QString() : it.key());
    for (const Unit &u : std::as_const(m_units)) {
        Finding f;
        QVector<int> now;
        QVector<bool> line;
        bool gap = true, inSnapshots = true;
        const auto end = [&] {
            if (now.isEmpty())
                return;
            Passage p;
            int close = 0;
            for (int k = 0; k < now.size(); ++k) {
                const int s = now.at(k);
                const QString c = compared(m_sentences.at(s));
                const int n = int(wordsOf(c).size());
                p.sentences << (line.at(k) ? QStringLiteral("\n") : QString()) + m_sentences.at(s).trimmed();
                close += m_similar.has(c) ? n : 0;
                inSnapshots = inSnapshots && m_snap.contains(c);
            }
            complete(&p);
            p.similar = close == p.words; // (one sentence that nothing is like, and the whole passage is shown)
            f.words += p.words;
            f.newWords += p.similar ? 0 : p.words;
            f.passages << p;
            now.clear();
            line.clear();
        };
        for (int i = 0; i < u.sentences.size(); ++i) {
            const int s = u.sentences.at(i);
            if (!u.together.at(i))
                gap = true;
            if (told.at(s)) {
                gap = true;
                continue;
            }
            told[s] = true;
            if (const auto d = m_dropped.isEmpty() ? m_dropped.cend() : m_dropped.constFind(oldpassages::markOf(compared(m_sentences.at(s)))); d != m_dropped.cend() && d.value() >= u.when) {
                gap = true; // (the writer deleted it from the collection, and no copy since then has it)
                continue;
            }
            if (gap)
                end();
            gap = false;
            now << s;
            line << u.line.at(i);
        }
        end();
        if (f.passages.isEmpty())
            continue;
        f.what = u.what;
        f.id = u.id;
        if (f.id.isEmpty() && !u.title.isEmpty()) { // (a copy that is named by the title: "Chapter 3 text")
            f.id = byTitle.value(u.title);
            if (f.id.isEmpty())
                f.id = byTitle.value(u.title.section(QLatin1Char(' '), 0, -2));
        }
        f.title = m_titles.contains(f.id) ? m_titles.value(f.id) : m_oldTitles.contains(f.id) ? m_oldTitles.value(f.id).second : u.title;
        f.documentGone = !f.id.isEmpty() && f.id != QLatin1String("PROJECT") && f.id != QLatin1String("schema") && !m_titles.contains(f.id) && !m_types.contains(f.id);
        f.inTrash = m_trash.contains(f.id);
        f.from = u.from;
        f.copy = u.copy;
        f.when = u.when;
        f.inSnapshot = inSnapshots;
        m_r.findings << f;
    }
    std::stable_sort(m_r.findings.begin(), m_r.findings.end(), [](const Finding &a, const Finding &b) {
        const bool an = a.newWords > 0, bn = b.newWords > 0;
        return an != bn ? an : a.when > b.when;
    });
    std::stable_sort(m_r.kept.begin(), m_r.kept.end(), [](const Finding &a, const Finding &b) { return a.when > b.when; });
    for (Finding &f : m_r.kept) {
        if (m_titles.contains(f.id))
            f.title = m_titles.value(f.id);
        f.documentGone = !f.id.isEmpty() && f.id != QLatin1String("PROJECT") && f.id != QLatin1String("schema") && !m_titles.contains(f.id) && !m_types.contains(f.id);
        f.inTrash = m_trash.contains(f.id);
    }
    for (LostFile &f : m_r.lostFiles)
        f.title = m_titles.contains(f.id) ? m_titles.value(f.id) : m_oldTitles.value(f.id).second;
    std::stable_sort(m_r.lostFiles.begin(), m_r.lostFiles.end(), [](const LostFile &a, const LostFile &b) { return a.when > b.when; });
}

Result Looker::run()
{
    QElapsedTimer t;
    t.start();
    m_r.syncFolder = !crypto::keyfolder::syncProgramIn(m_o.folder).isEmpty();
    project();
    if (!m_r.stopped && m_r.error.isEmpty())
        ownCopies();
    if (!m_r.stopped && m_r.error.isEmpty())
        otherCopies();
    if (!m_r.stopped && m_r.error.isEmpty())
        finish();
    m_r.ok = !m_r.stopped && m_r.error.isEmpty();
    m_r.seconds = int(t.elapsed() / 1000);
    return m_r;
}

bool Looker::isWhole(const QString &backup, QString *why)
{
    Copy c;
    c.path = backup;
    c.bytes = QFileInfo(backup).size();
    QString index;
    const std::shared_ptr<Tree> there = treeOf(c, &index);
    if (!there) {
        *why = m_r.stopped ? say(QT_TRANSLATE_NOOP("qb::projectcheck", "It was stopped.")) : c.reason;
        return false;
    }
    const QStringList l = there->files();
    const QSet<QString> has(l.begin(), l.end());
    const Folder here(m_o.folder);
    const QStringList files = here.files();
    // the fonts that lie beside the backup (core/BackupFonts.h) count as part of it when they are there, whole
    const backup::fonts::List beside = backup::fonts::listOf(backup);
    const auto liesBeside = [&](const QString &rel) {
        QFile f(m_o.folder + QLatin1Char('/') + rel);
        QCryptographicHash h(QCryptographicHash::Sha256);
        if (beside.state != backup::fonts::List::State::Beside || !f.open(QIODevice::ReadOnly) || !h.addData(&f))
            return false;
        const QString sum = QString::fromLatin1(h.result().toHex());
        return std::any_of(beside.fonts.begin(), beside.fonts.end(), [&](const backup::fonts::Font &x) {
            return x.file.startsWith(sum) && !backup::fonts::find(x, beside.folder, {QFileInfo(backup).absolutePath()}).isEmpty();
        });
    };
    int done = 0;
    for (const QString &rel : files) {
        if (!go(Step::Compare, done++, int(files.size()), rel)) {
            *why = say(QT_TRANSLATE_NOOP("qb::projectcheck", "It was stopped."));
            return false;
        }
        const QString name = baseName(rel);
        const Area a = roleOf(rel).area;
        // (what no backup has: who has the project open, the state of Live Sync, files of a save or a conversion that was cut off)
        if (a == Area::LiveSync || a == Area::LiveSyncKept || a == Area::Leftovers || rel == QLatin1String("livesync-replica.json") || rel == QLatin1String("settings/journal.json")
            || rel.startsWith(QLatin1String("settings/lock")) || a == Area::Layouts) // (the window's layout may be written at any moment)
            continue;
        if ((a == Area::Fonts || a == Area::FontsUnused) && !has.contains(rel) && liesBeside(rel))
            continue;
        QByteArray one, other;
        if (!has.contains(rel) || !here.read(rel, &one, why) || !there->read(rel, &other, why) || one != other) {
            *why = say(QT_TRANSLATE_NOOP("qb::projectcheck", "%1 is not in it as it is in the project.")).arg(QDir::toNativeSeparators(rel));
            return false;
        }
    }
    return true;
}

} // namespace

bool isWhole(const Options &options, const QString &backup, QString *why, const Progress &progress) { return Looker(options, progress).isWhole(backup, why); }

Result look(const Options &options, const Progress &progress)
{
    Options o = options;
    if (!o.now.isValid())
        o.now = QDateTime::currentDateTime();
    return Looker(o, progress).run();
}

} // namespace projectcheck
} // namespace qb
