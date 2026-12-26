#include "text/FontFaces.h"

#include "text/WinFontFiles.h"

#include <QFile>
#include <QFontDatabase>
#include <QFontInfo>
#include <QGuiApplication>
#include <QList>
#include <QMutex>
#include <atomic>
#include <utility>
#include <QMap>
#include <QSet>
#include <QTimer>
#include <cmath>

// Qt's own font list (Qt 6.4.2, the version of the AppImage's runtime; see FontFaces.h)
// Linux only: on Windows Qt does not list fonts through FreeType, and separate() does nothing (W1).
// Android (A0, 2026-11-14): nothing either for now (Qt defines Q_OS_LINUX there too; not tried on Android's fonts).
#include <private/qfontdatabase_p.h>

namespace qb {
namespace fontfaces {

namespace {

// families made by separate() since Qt last read its fonts: new family -> family it came from
QHash<QString, QString> s_made;
// install() itself tells the font lists about the new families: not a new reading of the fonts
bool s_telling = false;

bool oneOf(const QString &lowerWord, std::initializer_list<const char *> words)
{
    for (const char *w : words)
        if (lowerWord == QLatin1String(w))
            return true;
    return false;
}

// ---- the named faces of a variable font, read from the font file (nothing is written)
//
// Qt 6.4 lists a variable font file once per named face (fontconfig's index (n + 1) * 65536
// for the n-th face of the font's 'fvar' table) and once as a whole (index 0, no style
// name). Depending on the order in which fontconfig reports them, the whole one takes the
// place of a named face of the same weight, or all named faces of that weight are filed
// under the whole one, which has no name (seen with Source Serif 4: "SmText" drew the face
// of "Regular"; or "Regular", "Caption", "SmText", "Subhead" and "Display" became one face).
// The faces of a variable font are therefore taken from the font itself.

struct NamedFace {
    QString style;          // the face's name in the font ("Banner Bold")
    int index = 0;          // fontconfig's index of the face
    int weight = 400;       // 'wght', else from the name
    int stretch = 0;        // 'wdth' in percent, 0 = not given
    QFont::Style slant = QFont::StyleNormal;
};

quint16 be16(const QByteArray &b, qsizetype at)
{
    if (at < 0 || at + 2 > b.size())
        return 0;
    return quint16((uchar(b[at]) << 8) | uchar(b[at + 1]));
}

quint32 be32(const QByteArray &b, qsizetype at)
{
    if (at < 0 || at + 4 > b.size())
        return 0;
    return (quint32(be16(b, at)) << 16) | be16(b, at + 2);
}

double fixed(const QByteArray &b, qsizetype at) { return double(qint32(be32(b, at))) / 65536.0; }

int weightOfName(const QString &style)
{
    const StyleParts p = parseStyle(style);
    const QString w = p.weight.toLower().remove(QLatin1Char(' '));
    if (w.isEmpty())
        return 400;
    if (oneOf(w, {"thin", "hairline"}))
        return 100;
    if (oneOf(w, {"extralight", "ultralight"}))
        return 200;
    if (w == QLatin1String("light"))
        return 300;
    if (oneOf(w, {"semilight", "demilight"}))
        return 350;
    if (w == QLatin1String("medium"))
        return 500;
    if (oneOf(w, {"semibold", "demibold", "demi"}))
        return 600;
    if (w == QLatin1String("bold"))
        return 700;
    if (oneOf(w, {"extrabold", "ultrabold"}))
        return 800;
    return 900; // heavy, black ...
}

// the named faces of one face of a font file (empty: not a variable font with named faces)
// data: the bytes of a font that was given to Qt as bytes (0.111.0: a font of a project); empty for one read from its file
QList<NamedFace> namedFaces(const QString &fileName, int faceIndex, const QByteArray &data)
{
    static QHash<QString, QList<NamedFace>> cache;
    const QString cacheKey = fileName + QLatin1Char('#') + QString::number(faceIndex & 0xffff);
    if (data.isEmpty())
        if (auto it = cache.constFind(cacheKey); it != cache.constEnd())
            return it.value();
    QList<NamedFace> result;
    QFile f(fileName);
    if (!data.isEmpty() || (f.size() > 0 && f.size() < 256 * 1024 * 1024 && f.open(QIODevice::ReadOnly))) {
        const QByteArray b = data.isEmpty() ? f.readAll() : data;
        qsizetype sfnt = 0;
        if (b.startsWith("ttcf")) // a collection: the offset table of this face
            sfnt = be32(b, 12 + 4 * (faceIndex & 0xffff));
        const int tables = be16(b, sfnt + 4);
        qsizetype fvar = -1, name = -1, os2 = -1;
        for (int t = 0; t < tables; ++t) {
            const qsizetype rec = sfnt + 12 + 16 * t;
            const QByteArray tag = b.mid(rec, 4);
            if (tag == "fvar")
                fvar = be32(b, rec + 8);
            else if (tag == "name")
                name = be32(b, rec + 8);
            else if (tag == "OS/2")
                os2 = be32(b, rec + 8);
        }
        if (fvar > 0 && name > 0) {
            // the strings of the name table, Windows English first
            auto nameString = [&](int id) {
                const int n = be16(b, name + 2);
                const qsizetype strings = name + be16(b, name + 4);
                QString best;
                int bestRank = 0;
                for (int r = 0; r < n; ++r) {
                    const qsizetype rec = name + 6 + 12 * r;
                    if (be16(b, rec + 6) != id)
                        continue;
                    const int platform = be16(b, rec), encoding = be16(b, rec + 2), language = be16(b, rec + 4);
                    const qsizetype at = strings + be16(b, rec + 10);
                    const int len = be16(b, rec + 8);
                    if (at + len > b.size())
                        continue;
                    int rank = 0;
                    QString s;
                    if (platform == 3 && (encoding == 1 || encoding == 10)) {
                        for (int i = 0; i + 1 < len; i += 2)
                            s += QChar(be16(b, at + i));
                        rank = language == 0x409 ? 3 : 2;
                    } else if (platform == 1 && encoding == 0) {
                        s = QString::fromLatin1(b.constData() + at, len);
                        rank = 1;
                    }
                    if (rank > bestRank) {
                        bestRank = rank;
                        best = s;
                    }
                }
                return best;
            };
            // the font as a whole is italic (the italic file of a pair)
            const bool fileItalic = os2 > 0 && (be16(b, os2 + 62) & 1);
            const qsizetype axesOffset = be16(b, fvar + 4);
            const int axisCount = be16(b, fvar + 8), axisSize = be16(b, fvar + 10);
            const int instanceCount = be16(b, fvar + 12), instanceSize = be16(b, fvar + 14);
            int wght = -1, wdth = -1, ital = -1, slnt = -1;
            for (int a = 0; a < axisCount; ++a) {
                const QByteArray tag = b.mid(fvar + axesOffset + qsizetype(a) * axisSize, 4);
                if (tag == "wght")
                    wght = a;
                else if (tag == "wdth")
                    wdth = a;
                else if (tag == "ital")
                    ital = a;
                else if (tag == "slnt")
                    slnt = a;
            }
            QSet<QString> seen;
            for (int i = 0; i < instanceCount; ++i) {
                const qsizetype rec = fvar + axesOffset + qsizetype(axisCount) * axisSize + qsizetype(i) * instanceSize;
                if (rec + 4 + 4 * axisCount > b.size())
                    break;
                NamedFace nf;
                nf.style = nameString(be16(b, rec)).trimmed();
                if (nf.style.isEmpty() || seen.contains(nf.style.toLower()))
                    continue;
                seen.insert(nf.style.toLower());
                auto coord = [&](int axis) { return fixed(b, rec + 4 + 4 * axis); };
                nf.index = ((i + 1) << 16) | (faceIndex & 0xffff);
                nf.weight = wght >= 0 ? qBound(1, int(std::lround(coord(wght))), 1000) : weightOfName(nf.style);
                nf.stretch = wdth >= 0 ? qBound(1, int(std::lround(coord(wdth))), 4000) : 0;
                if ((ital >= 0 && coord(ital) >= 0.5) || (ital < 0 && slnt < 0 && fileItalic)
                    || parseStyle(nf.style).italic)
                    nf.slant = QFont::StyleItalic;
                else if (slnt >= 0 && std::fabs(coord(slnt)) > 0.01)
                    nf.slant = QFont::StyleOblique;
                result.append(nf);
            }
        }
    }
    if (data.isEmpty())
        cache.insert(cacheKey, result);
    return result;
}

} // namespace

QString StyleParts::styleInDesign() const
{
    QString s = weight;
    if (italic)
        s = s.isEmpty() ? QStringLiteral("Italic") : s + QStringLiteral(" Italic");
    return s.isEmpty() ? QStringLiteral("Regular") : s;
}

StyleParts parseStyle(const QString &styleName)
{
    StyleParts p;
    QString s = styleName;
    s.replace(QLatin1Char('-'), QLatin1Char(' ')).replace(QLatin1Char('_'), QLatin1Char(' '));
    const QStringList raw = s.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    // "Semi Bold", "Extra Light", "Ultra Condensed" ... count as one word
    QStringList words;
    for (int i = 0; i < raw.size(); ++i) {
        const QString lw = raw[i].toLower();
        if (oneOf(lw, {"semi", "demi", "extra", "ultra"}) && i + 1 < raw.size()) {
            words << raw[i] + raw[i + 1];
            ++i;
        } else {
            words << raw[i];
        }
    }
    QStringList design, weight;
    for (const QString &w : words) {
        const QString lw = w.toLower();
        if (oneOf(lw, {"italic", "oblique", "slanted", "inclined", "kursiv"}))
            p.italic = true;
        else if (oneOf(lw, {"regular", "normal", "roman", "upright", "plain", "book", "standard"}))
            ; // the regular weight
        else if (oneOf(lw, {"thin", "hairline", "extralight", "ultralight", "light", "semilight", "demilight", "medium",
                            "semibold", "demibold", "demi", "bold", "extrabold", "ultrabold", "heavy", "black",
                            "extrablack", "ultrablack"}))
            weight << w;
        else
            design << w;
    }
    p.design = design.join(QLatin1Char(' '));
    p.weight = weight.join(QLatin1Char(' '));
    return p;
}

int separate()
{
    return 0;
}

QFont::StyleHint genericHint(const QString &family)
{
    const QString f = family.trimmed();
    if (f.compare(QLatin1String("monospace"), Qt::CaseInsensitive) == 0)
        return QFont::Monospace;
    if (f.compare(QLatin1String("serif"), Qt::CaseInsensitive) == 0)
        return QFont::Serif;
    if (f.compare(QLatin1String("sans-serif"), Qt::CaseInsensitive) == 0)
        return QFont::SansSerif;
    return QFont::AnyStyle;
}

QString genericTarget(const QString &generic, const QString &plainFamily, bool plainFixed, const QString &hintedFamily,
                      bool hintedFixed, const QString &defaultFamily)
{
    const QFont::StyleHint hint = genericHint(generic);
    if (hint == QFont::AnyStyle || hintedFamily.isEmpty())
        return QString();
    if (hint == QFont::Monospace) {
        // a monospace name that already gives a fixed-pitch font is known (Linux); a hint that gives none is no help
        if (plainFixed || !hintedFixed)
            return QString();
        return hintedFamily;
    }
    // serif and sans-serif: the name is unknown when it fell through to the default font and the hint gives another
    if (plainFamily.compare(defaultFamily, Qt::CaseInsensitive) != 0
        || hintedFamily.compare(plainFamily, Qt::CaseInsensitive) == 0)
        return QString();
    return hintedFamily;
}

void mapGenericFamilies()
{
    if (!qGuiApp)
        return;
    const QString defaultFamily = QFontInfo(QFont()).family();
    for (const QString &name : {QStringLiteral("monospace"), QStringLiteral("serif"), QStringLiteral("sans-serif")}) {
        if (!QFont::substitutes(name).isEmpty())
            continue; // mapped already (or by the platform)
        const QFontInfo plain{QFont(name)};
        QFont hinted(name);
        hinted.setStyleHint(genericHint(name));
        const QFontInfo h{hinted};
        QString target = genericTarget(name, plain.family(), plain.fixedPitch(), h.family(), h.fixedPitch(), defaultFamily);
        if (target.isEmpty() && genericHint(name) == QFont::Monospace && !plain.fixedPitch()) {
            const QFont fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
            const QFontInfo fi{fixed};
            target = genericTarget(name, plain.family(), plain.fixedPitch(), fi.family(), fi.fixedPitch(), defaultFamily);
        }
        if (!target.isEmpty())
            QFont::insertSubstitution(name, target);
    }
}

void fontsAdded()
{
    if (!qGuiApp || qEnvironmentVariableIntValue("QB_KEEP_FONT_FAMILIES") == 1)
        return;
    const QStringList now = QFontDatabase::families();
    for (auto it = s_made.begin(); it != s_made.end();) {
        if (now.contains(it.key()))
            ++it;
        else
            it = s_made.erase(it); // gone with the old list
    }
    if (separate() > 0) {
        s_telling = true;
        emit qGuiApp->fontDatabaseChanged();
        s_telling = false;
    }
}

void install()
{
    (void)resolve(QStringLiteral("serif")); // (its list is told of new fonts before any window that asks it again: 0.111.0)
    mapGenericFamilies();
    // QB_KEEP_FONT_FAMILIES=1 leaves Qt's list of fonts as it is (to compare, or if
    // a font ever looks wrong because of the separation)
    if (!qGuiApp || qEnvironmentVariableIntValue("QB_KEEP_FONT_FAMILIES") == 1)
        return;
    separate();
    static bool connected = false;
    if (connected)
        return;
    connected = true;
    // The fonts changed while the program runs: a font added (Qt 6.4 adds it to its list)
    // or removed (Qt reads all fonts anew, without the families made here). Separate again
    // once the list is there, then tell the font lists, which updated themselves before.
    QObject::connect(qGuiApp, &QGuiApplication::fontDatabaseChanged, qGuiApp, [] {
        if (s_telling)
            return;
        QTimer::singleShot(0, qGuiApp, [] { fontsAdded(); });
    });
}

QHash<QString, QString> separatedFamilies()
{
    return s_made;
}

// ---- font names that are not families (0.60.3)

static QString squeezed(const QString &s)
{
    QString out;
    out.reserve(s.size());
    for (const QChar c : s)
        if (c.isLetterOrNumber())
            out += c;
    return out;
}

// What was worked out, kept until the fonts change (every text that is read asks again).
static QMutex s_namesLock;
static std::atomic<bool> s_namesDirty{true}; // set without the lock: the signal may come while it is held
static QHash<QString, QString> s_familiesByKey; // "sitkatext" -> "Sitka Text"
static QHash<QString, Resolved> s_resolved;

static const QHash<QString, QString> &familiesByKey()
{
    static bool hooked = false;
    if (!hooked && qGuiApp) {
        hooked = true;
        QObject::connect(qGuiApp, &QGuiApplication::fontDatabaseChanged, qGuiApp, [] { s_namesDirty = true; });
    }
    if (s_namesDirty) {
        s_familiesByKey.clear();
        s_resolved.clear();
        for (const QString &f : QFontDatabase::families()) {
            const QString k = squeezed(f).toLower();
            if (!s_familiesByKey.contains(k) || f.size() < s_familiesByKey.value(k).size())
                s_familiesByKey.insert(k, f);
        }
        s_namesDirty = false;
    }
    return s_familiesByKey;
}

static Resolved resolveUnlocked(const QString &name);

Resolved resolve(const QString &name)
{
    QMutexLocker lock(&s_namesLock);
    familiesByKey();
    const auto hit = s_resolved.constFind(name);
    if (hit != s_resolved.constEnd())
        return *hit;
    const Resolved r = resolveUnlocked(name);
    s_resolved.insert(name, r);
    return r;
}

static Resolved resolveUnlocked(const QString &name)
{
    Resolved r;
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return r;
    const QHash<QString, QString> &fams = s_familiesByKey;
    QString stem = squeezed(trimmed); // the case is kept for the words of a name such as "SitkaText"
    auto found = [&](const QString &s) { return fams.value(s.toLower()); };
    if (QString f = found(stem); !f.isEmpty()) {
        r.family = f;
        if (f.compare(trimmed, Qt::CaseInsensitive) == 0)
            return r; // a family as it is
    }
    // style words at the end, as in face and PostScript names: "...BoldItalic", "...-ItalicMT"
    static const struct {
        const char *word;
        bool bold, italic;
    } words[] = {{"bolditalic", true, true}, {"boldoblique", true, true}, {"semibolditalic", false, true}, {"italic", false, true},
                 {"oblique", false, true}, {"semibold", false, false}, {"demibold", false, false}, {"extrabold", false, false},
                 {"bold", true, false}, {"regular", false, false}, {"medium", false, false}, {"light", false, false},
                 {"book", false, false}, {"psmt", false, false}, {"mt", false, false}, {"ps", false, false}};
    bool changed = true;
    while (r.family.isEmpty() && changed) {
        changed = false;
        for (const auto &w : words) {
            const QLatin1String word(w.word);
            if (stem.size() > word.size() + 1 && stem.endsWith(word, Qt::CaseInsensitive)) {
                stem.chop(word.size());
                r.bold = r.bold || w.bold;
                r.italic = r.italic || w.italic;
                changed = true;
                r.family = found(stem);
                break;
            }
        }
    }
    // a design that is not a family of its own here: "SitkaText" -> "Sitka"
    if (r.family.isEmpty()) {
        QStringList parts;
        QString cur;
        for (int i = 0; i < stem.size(); ++i) {
            if (i > 0 && stem.at(i).isUpper() && !cur.isEmpty() && !stem.at(i - 1).isUpper()) {
                parts << cur;
                cur.clear();
            }
            cur += stem.at(i);
        }
        if (!cur.isEmpty())
            parts << cur;
        while (parts.size() > 1 && r.family.isEmpty()) {
            parts.removeLast();
            r.family = found(parts.join(QString()));
            r.otherDesign = !r.family.isEmpty();
        }
    }
    return r;
}

Resolved substituteUnknown(const QString &name)
{
    const Resolved r = resolve(name);
    const QString n = name.trimmed();
    if (r.family.isEmpty() || r.family.compare(n, Qt::CaseInsensitive) == 0)
        return r;
    if (!QFont::substitutes(n).contains(r.family))
        QFont::insertSubstitution(n, r.family);
    return r;
}

bool isGeneric(const QString &name)
{
    static const QStringList generic{QStringLiteral("serif"), QStringLiteral("sans-serif"), QStringLiteral("sans serif"),
                                     QStringLiteral("sans"), QStringLiteral("monospace"), QStringLiteral("cursive"),
                                     QStringLiteral("fantasy"), QStringLiteral("system-ui")};
    return generic.contains(name.trimmed(), Qt::CaseInsensitive);
}

bool isMissing(const QString &name)
{
    const QString n = name.trimmed();
    if (n.isEmpty() || n.startsWith(QLatin1Char('.')) || isGeneric(n))
        return false;
    const Resolved r = resolve(n);
    return r.family.isEmpty() || r.otherDesign;
}

QList<FamilyFile> filesOf(const QString &family)
{
    QList<FamilyFile> result;
    if (!qGuiApp || family.trimmed().isEmpty())
        return result;
    (void)QFontDatabase::families(); // makes Qt read its fonts
    // the fonts given to Qt by this program: from its own folder (as files), or that came with a project (as bytes)
    if (const QFontDatabasePrivate *d = QFontDatabasePrivate::instance())
        for (const QFontDatabasePrivate::ApplicationFont &font : d->applicationFonts)
            for (const QFontDatabasePrivate::ApplicationFont::Properties &face : font.properties)
                if (face.familyName.compare(family, Qt::CaseInsensitive) == 0) {
                    result.append({font.fileName, !font.data.isEmpty() || font.fileName.startsWith(QLatin1Char(':'))});
                    break;
                }
    // Qt's list of the system's fonts does not keep the names of the files here; what Windows says is kept until the fonts change
    static QHash<QString, QStringList> known;
    static const bool hooked = [] {
        QObject::connect(qGuiApp, &QGuiApplication::fontDatabaseChanged, qGuiApp, [] { known.clear(); });
        return true;
    }();
    Q_UNUSED(hooked)
    const QString key = family.trimmed().toLower();
    if (!known.contains(key))
        known.insert(key, winfonts::filesOf(family));
    for (const QString &path : known.value(key))
        result.append({path, false});
    return result;
}

} // namespace fontfaces
} // namespace qb
