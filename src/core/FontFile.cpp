#include "core/FontFile.h"

#include <QCryptographicHash>
#include <QHash>

namespace qb {
namespace fontfile {

namespace {

// Reads big-endian numbers; a place outside the bytes sets `bad` and gives 0
struct Reader {
    const uchar *d;
    qsizetype size;
    bool bad = false;
    explicit Reader(const QByteArray &b) : d(reinterpret_cast<const uchar *>(b.constData())), size(b.size()) {}
    bool has(quint64 at, quint64 len) const { return at <= quint64(size) && len <= quint64(size) - at; }
    quint16 u16(quint64 at)
    {
        if (!has(at, 2)) {
            bad = true;
            return 0;
        }
        return quint16((d[at] << 8) | d[at + 1]);
    }
    quint32 u32(quint64 at)
    {
        if (!has(at, 4)) {
            bad = true;
            return 0;
        }
        return (quint32(d[at]) << 24) | (quint32(d[at + 1]) << 16) | (quint32(d[at + 2]) << 8) | quint32(d[at + 3]);
    }
};

constexpr quint32 tag(char a, char b, char c, char e)
{
    return (quint32(uchar(a)) << 24) | (quint32(uchar(b)) << 16) | (quint32(uchar(c)) << 8) | quint32(uchar(e));
}

struct Table {
    quint32 offset = 0, length = 0;
};

void addName(QStringList *list, const QString &name)
{
    const QString n = name.trimmed();
    if (!n.isEmpty() && n.size() <= 200 && !list->contains(n, Qt::CaseInsensitive))
        list->append(n);
}

bool readNames(Reader &r, const Table &t, Face *face)
{
    if (t.length < 6)
        return false;
    const int count = r.u16(t.offset + 2);
    const quint32 strings = r.u16(t.offset + 4);
    if (quint64(6) + quint64(count) * 12 > t.length || strings > t.length)
        return false;
    int styleRank = 0;
    for (int i = 0; i < count; ++i) {
        const quint64 rec = quint64(t.offset) + 6 + quint64(i) * 12;
        const int platform = r.u16(rec), encoding = r.u16(rec + 2), language = r.u16(rec + 4), id = r.u16(rec + 6);
        const quint32 length = r.u16(rec + 8), offset = r.u16(rec + 10);
        const bool family = id == 1 || id == 16 || id == 21, style = id == 2 || id == 17;
        if (!family && !style)
            continue;
        if (quint64(strings) + offset + length > t.length)
            continue; // (a record that points nowhere: the others count)
        const quint64 at = quint64(t.offset) + strings + offset;
        QString s;
        if (platform == 0 || (platform == 3 && (encoding == 0 || encoding == 1 || encoding == 10))) {
            for (quint32 k = 0; k + 1 < length; k += 2)
                s += QChar(r.u16(at + k));
        } else if (platform == 1 && encoding == 0) {
            bool plain = true; // (Mac Roman agrees with ASCII only)
            for (quint32 k = 0; k < length; ++k)
                plain = plain && r.d[at + k] < 0x80;
            if (!plain)
                continue;
            s = QString::fromLatin1(reinterpret_cast<const char *>(r.d + at), qsizetype(length));
        } else {
            continue;
        }
        s.remove(QChar(0));
        if (family)
            addName(&face->families, s);
        else {
            const int rank = (id == 17 ? 4 : 0) + (platform == 3 && language == 0x409 ? 2 : 1);
            if (rank > styleRank) {
                styleRank = rank;
                face->style = s.trimmed();
            }
        }
    }
    return !face->families.isEmpty();
}

// the face whose table directory starts at `at`; "" or the reason it is refused
QString readFace(Reader &r, quint64 at, bool *cff, Face *face)
{
    const quint32 version = r.u32(at);
    if (version != 0x00010000 && version != tag('t', 'r', 'u', 'e') && version != tag('O', 'T', 'T', 'O'))
        return QStringLiteral("not a font of outlines");
    const int count = r.u16(at + 4);
    if (r.bad || count < 4 || count > 256 || !r.has(at + 12, quint64(count) * 16))
        return QStringLiteral("a table directory that is not sane");
    QHash<quint32, Table> tables;
    for (int i = 0; i < count; ++i) {
        const quint64 rec = at + 12 + quint64(i) * 16;
        const quint32 name = r.u32(rec);
        const Table t{r.u32(rec + 8), r.u32(rec + 12)};
        if (!r.has(t.offset, t.length))
            return QStringLiteral("a table lies outside the file");
        if (tables.contains(name))
            return QStringLiteral("a table is listed twice");
        tables.insert(name, t);
    }
    for (const quint32 need : {tag('h', 'e', 'a', 'd'), tag('m', 'a', 'x', 'p'), tag('c', 'm', 'a', 'p'), tag('h', 'h', 'e', 'a'),
                               tag('h', 'm', 't', 'x'), tag('n', 'a', 'm', 'e')})
        if (!tables.contains(need) || tables.value(need).length < 4)
            return QStringLiteral("a table that every font needs is missing");
    const Table head = tables.value(tag('h', 'e', 'a', 'd'));
    if (head.length < 54 || r.u32(quint64(head.offset) + 12) != 0x5F0F3CF5)
        return QStringLiteral("the head table is not one");
    const bool outlinesTt = tables.value(tag('g', 'l', 'y', 'f')).length > 0 && tables.value(tag('l', 'o', 'c', 'a')).length > 0;
    const bool outlinesCff = tables.value(tag('C', 'F', 'F', ' ')).length > 0 || tables.value(tag('C', 'F', 'F', '2')).length > 0;
    if (!outlinesTt && !outlinesCff)
        return QStringLiteral("a bitmap font");
    *cff = version == tag('O', 'T', 'T', 'O');
    const Table os2 = tables.value(tag('O', 'S', '/', '2'));
    if (os2.length >= 10)
        face->restricted = (r.u16(quint64(os2.offset) + 8) & 0x0002) != 0;
    if (!readNames(r, tables.value(tag('n', 'a', 'm', 'e')), face))
        return QStringLiteral("the font has no name");
    return r.bad ? QStringLiteral("the file is cut off") : QString();
}

} // namespace

bool isFontName(const QString &n, QString *hash)
{
    if (n.size() != 36 || n.at(32) != QLatin1Char('.'))
        return false;
    for (int i = 0; i < 32; ++i) {
        const ushort c = n.at(i).unicode();
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return false;
    }
    const QString suffix = n.mid(33);
    if (suffix != QLatin1String("ttf") && suffix != QLatin1String("otf") && suffix != QLatin1String("ttc") && suffix != QLatin1String("otc"))
        return false;
    if (hash)
        *hash = n.left(32);
    return true;
}

bool Info::restricted() const
{
    for (const Face &f : faces)
        if (f.restricted)
            return true;
    return false;
}

bool Info::provides(const QString &family) const
{
    for (const Face &f : faces)
        if (f.families.contains(family, Qt::CaseInsensitive))
            return true;
    return false;
}

QStringList Info::families() const
{
    QStringList l;
    for (const Face &f : faces)
        for (const QString &n : f.families)
            addName(&l, n);
    return l;
}

Info inspect(const QByteArray &bytes)
{
    Info info;
    if (bytes.size() > kMaxBytes) {
        info.error = QStringLiteral("larger than 64 MiB");
        return info;
    }
    Reader r(bytes);
    QList<quint32> starts;
    const quint32 first = r.u32(0);
    const bool collection = first == tag('t', 't', 'c', 'f');
    if (collection) {
        const quint32 version = r.u32(4), count = r.u32(8);
        if (r.bad || (version != 0x00010000 && version != 0x00020000) || count < 1 || count > quint32(kMaxFaces)) {
            info.error = QStringLiteral("a collection header that is not sane");
            return info;
        }
        for (quint32 i = 0; i < count; ++i)
            starts << r.u32(12 + quint64(i) * 4);
    } else {
        starts << 0;
    }
    bool cff = false;
    for (const quint32 at : std::as_const(starts)) {
        Face f;
        bool c = false;
        const QString why = readFace(r, at, &c, &f);
        if (!why.isEmpty() || r.bad) {
            info.error = why.isEmpty() ? QStringLiteral("the file is cut off") : why;
            info.faces.clear();
            return info;
        }
        if (info.faces.isEmpty())
            cff = c;
        info.faces << f;
    }
    info.suffix = collection ? (cff ? QStringLiteral("otc") : QStringLiteral("ttc")) : (cff ? QStringLiteral("otf") : QStringLiteral("ttf"));
    info.ok = true;
    return info;
}

QString nameFor(const QByteArray &bytes, Info *out)
{
    const Info info = inspect(bytes);
    if (out)
        *out = info;
    if (!info.ok)
        return QString();
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex().left(32)) + QLatin1Char('.') + info.suffix;
}

bool check(const QString &fileName, const QByteArray &bytes, QString *why, Info *out)
{
    auto no = [why](const QString &text) {
        if (why)
            *why = text;
        return false;
    };
    QString hash;
    if (!isFontName(fileName, &hash))
        return no(QStringLiteral("not the name of a font file"));
    if (bytes.size() > kMaxBytes)
        return no(QStringLiteral("larger than 64 MiB"));
    if (QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex().left(32)) != hash)
        return no(QStringLiteral("the content does not fit the name"));
    const Info info = inspect(bytes);
    if (out)
        *out = info;
    if (!info.ok)
        return no(info.error);
    if (info.suffix != fileName.mid(33))
        return no(QStringLiteral("the ending does not fit the content"));
    return true;
}

} // namespace fontfile
} // namespace qb
