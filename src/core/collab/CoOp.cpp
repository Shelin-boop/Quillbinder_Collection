#include "core/collab/CoOp.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <cmath>

namespace qb {
namespace collab {
namespace coop {

namespace {

bool isInt(const QJsonValue &v, double lo, double hi)
{
    if (!v.isDouble())
        return false;
    const double d = v.toDouble();
    return std::isfinite(d) && d == std::floor(d) && d >= lo && d <= hi;
}

constexpr double kMaxLength = 64.0 * 1024 * 1024;

} // namespace

quint32 sumOf(const QString &raw)
{
    quint32 h = 2166136261u;
    for (const QChar c : raw) {
        h ^= c.unicode();
        h *= 16777619u;
    }
    return h;
}

Edit diff(const QString &from, const QString &to)
{
    int start = 0;
    const int most = int(qMin(from.size(), to.size()));
    while (start < most && from.at(start) == to.at(start))
        ++start;
    int end = 0;
    while (end < most - start && from.at(from.size() - 1 - end) == to.at(to.size() - 1 - end))
        ++end;
    Edit e;
    e.pos = start;
    e.del = int(from.size()) - start - end;
    e.ins = to.mid(start, to.size() - start - end);
    return e;
}

bool askAgain(qint64 sinceOtherMoved, qint64 askingFor)
{
    const bool otherQuiet = sinceOtherMoved < 0 || sinceOtherMoved >= kIdleReleaseMs - 1000;
    return otherQuiet && askingFor >= 0 && askingFor < kAskAgainForMs;
}

bool apply(QString &raw, const Edit &e)
{
    if (e.pos < 0 || e.del < 0 || e.pos > raw.size() || qint64(e.pos) + e.del > raw.size())
        return false;
    raw.replace(e.pos, e.del, e.ins);
    return true;
}

bool carriable(const QString &piece)
{
    for (const QChar c : piece) {
        const char16_t u = c.unicode();
        if (u == 0xFFFC || u == 0xFDD0 || u == 0xFDD1 || u == 0xFDD2)
            return false;
    }
    return true;
}

// ---------------------------------------------------------------- the writer

void Writer::reset(const QString &raw)
{
    m_shadow = raw;
    m_edits.clear();
    m_needFull = true;
}

bool Writer::change(int pos, int removed, const QString &inserted)
{
    if (pos < 0 || removed < 0 || pos > m_shadow.size() || qint64(pos) + removed > m_shadow.size()) {
        // (a change the shadow does not know of: the watchers get the whole text next)
        m_needFull = true;
        return true;
    }
    const QString old = m_shadow.mid(pos, removed);
    if (old == inserted)
        return false; // a change of format only
    // the part that really changed (a change of format around it leaves its letters as they were)
    Edit e = diff(old, inserted);
    e.pos += pos;
    const QString gone = m_shadow.mid(e.pos, e.del);
    m_shadow.replace(e.pos, e.del, e.ins);
    if (!carriable(e.ins) || !carriable(gone) || e.ins.size() > kMaxPiece || m_edits.size() >= kMaxEdits)
        m_needFull = true;
    if (m_needFull)
        m_edits.clear(); // (the full copy carries it)
    else
        m_edits << e;
    return true;
}

QJsonObject Writer::take(const QString &doc, int cursor, bool forceFull)
{
    if (!hasPending() && !forceFull)
        return {};
    Message m;
    m.doc = doc;
    m.seq = ++m_seq;
    m.length = int(m_shadow.size());
    m.sum = sumOf(m_shadow);
    m.cursor = cursor;
    if (m_needFull || forceFull) {
        m.full = true;
        m.text = m_shadow;
    } else {
        m.edits = m_edits;
    }
    m_edits.clear();
    m_needFull = false;
    return write(m);
}

// ---------------------------------------------------------------- the message

QJsonObject write(const Message &m)
{
    QJsonObject o{{QStringLiteral("doc"), m.doc}, {QStringLiteral("seq"), m.seq}, {QStringLiteral("len"), m.length},
                  {QStringLiteral("sum"), double(m.sum)}, {QStringLiteral("cur"), m.cursor}};
    if (m.full) {
        o.insert(QStringLiteral("full"), true);
        QJsonArray chunks;
        const qsizetype n = (m.text.size() + kMaxPiece - 1) / kMaxPiece;
        if (n <= kMaxChunks)
            for (qsizetype i = 0; i < m.text.size(); i += kMaxPiece)
                chunks.append(m.text.mid(i, kMaxPiece));
        else
            o.insert(QStringLiteral("big"), true); // (too long for one message: the watchers wait for the commit)
        o.insert(QStringLiteral("text"), chunks);
    } else {
        QJsonArray edits;
        for (const Edit &e : m.edits)
            edits.append(QJsonArray{e.pos, e.del, e.ins});
        o.insert(QStringLiteral("edits"), edits);
    }
    if (!m.name.isEmpty())
        o.insert(QStringLiteral("name"), m.name);
    if (!m.color.isEmpty())
        o.insert(QStringLiteral("color"), m.color);
    if (!m.from.isEmpty())
        o.insert(QStringLiteral("from"), m.from);
    if (!m.window.isEmpty())
        o.insert(QStringLiteral("w"), m.window);
    return o;
}

bool read(const QJsonObject &o, Message *out, QString *why)
{
    auto fail = [why](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    Message m;
    const QJsonValue doc = o.value(QStringLiteral("doc"));
    if (!doc.isString() || doc.toString().isEmpty() || doc.toString().size() > 64)
        return fail(QStringLiteral("doc"));
    m.doc = doc.toString();
    if (!isInt(o.value(QStringLiteral("seq")), 1, 2.0e9))
        return fail(QStringLiteral("seq"));
    m.seq = o.value(QStringLiteral("seq")).toInt();
    if (!isInt(o.value(QStringLiteral("len")), 0, kMaxLength))
        return fail(QStringLiteral("len"));
    m.length = int(o.value(QStringLiteral("len")).toDouble());
    if (!isInt(o.value(QStringLiteral("sum")), 0, 4294967295.0))
        return fail(QStringLiteral("sum"));
    m.sum = quint32(o.value(QStringLiteral("sum")).toDouble());
    if (o.contains(QStringLiteral("cur"))) {
        if (!isInt(o.value(QStringLiteral("cur")), -1, kMaxLength))
            return fail(QStringLiteral("cur"));
        m.cursor = o.value(QStringLiteral("cur")).toInt();
    }
    m.full = o.value(QStringLiteral("full")).toBool();
    if (m.full) {
        const QJsonValue text = o.value(QStringLiteral("text"));
        if (!text.isArray() || text.toArray().size() > kMaxChunks)
            return fail(QStringLiteral("text"));
        for (const QJsonValue &v : text.toArray()) {
            if (!v.isString() || v.toString().size() > kMaxPiece)
                return fail(QStringLiteral("text"));
            m.text += v.toString();
        }
        if (!o.value(QStringLiteral("big")).toBool() && m.text.size() != m.length)
            return fail(QStringLiteral("len"));
    } else {
        const QJsonValue edits = o.value(QStringLiteral("edits"));
        if (!edits.isArray() || edits.toArray().size() > kMaxEdits)
            return fail(QStringLiteral("edits"));
        for (const QJsonValue &v : edits.toArray()) {
            const QJsonArray a = v.toArray();
            if (!v.isArray() || a.size() != 3 || !isInt(a.at(0), 0, kMaxLength) || !isInt(a.at(1), 0, kMaxLength) || !a.at(2).isString()
                || a.at(2).toString().size() > kMaxPiece)
                return fail(QStringLiteral("edits"));
            m.edits << Edit{a.at(0).toInt(), a.at(1).toInt(), a.at(2).toString()};
        }
    }
    for (const char *k : {"name", "color", "from", "w"}) {
        const QJsonValue v = o.value(QLatin1String(k));
        if (o.contains(QLatin1String(k)) && (!v.isString() || v.toString().size() > 100))
            return fail(QLatin1String(k));
    }
    m.name = o.value(QStringLiteral("name")).toString();
    m.color = o.value(QStringLiteral("color")).toString();
    static const QRegularExpression hex(QStringLiteral("^#[0-9a-fA-F]{6}$"));
    if (!m.color.isEmpty() && !hex.match(m.color).hasMatch())
        return fail(QStringLiteral("color"));
    m.from = o.value(QStringLiteral("from")).toString();
    m.window = o.value(QStringLiteral("w")).toString();
    if (out)
        *out = m;
    return true;
}

// ---------------------------------------------------------------- the reader

Reader::Result Reader::take(const Message &m, QString &raw, QList<Edit> *edits)
{
    if (edits)
        edits->clear();
    if (m.full) {
        if (m.text.size() != m.length || sumOf(m.text) != m.sum) {
            // (too long for one message, or damaged: the document waits for its next commit)
            m_seq = m.seq;
            m_inStep = false;
            return Result::OutOfStep;
        }
        m_seq = m.seq;
        const Edit e = diff(raw, m.text);
        if (!carriable(e.ins) || !carriable(raw.mid(e.pos, e.del))) {
            // (a picture or a note's anchor would be changed as a plain character: the document waits for its next commit)
            m_inStep = false;
            return Result::OutOfStep;
        }
        m_inStep = true;
        if (e.del == 0 && e.ins.isEmpty())
            return Result::Same;
        apply(raw, e);
        if (edits)
            *edits = {e};
        return Result::Applied;
    }
    if (!m_inStep)
        return Result::Ignored;
    if (m.seq != m_seq + 1) {
        m_inStep = false;
        return Result::OutOfStep;
    }
    QString next = raw;
    for (const Edit &e : m.edits)
        if (!apply(next, e)) {
            m_inStep = false;
            return Result::OutOfStep;
        }
    if (next.size() != m.length || sumOf(next) != m.sum) {
        m_inStep = false;
        return Result::OutOfStep;
    }
    m_seq = m.seq;
    raw = next;
    if (edits)
        *edits = m.edits;
    return m.edits.isEmpty() ? Result::Same : Result::Applied;
}

// ---------------------------------------------------------------- colors

// twelve colors that are told apart easily on a light and a dark page
static const char *const kColors[] = {"#e6194b", "#3cb44b", "#4363d8", "#f58231", "#911eb4", "#42d4f4",
                                      "#f032e6", "#9a6324", "#469990", "#800000", "#808000", "#000075"};

QColor standardColor(const QString &deviceId) { return QColor(QLatin1String(kColors[sumOf(deviceId) % 12])); }

QList<QColor> standardColors()
{
    QList<QColor> l;
    for (const char *c : kColors)
        l << QColor(QLatin1String(c));
    return l;
}

bool alike(const QColor &a, const QColor &b)
{
    if (!a.isValid() || !b.isValid())
        return false;
    // (the distance in RGB, the red and blue parts weighted as the eye weighs them; below 60 of about 765 two writers' marks look
    // the same)
    const int dr = a.red() - b.red(), dg = a.green() - b.green(), db = a.blue() - b.blue();
    const int rm = (a.red() + b.red()) / 2;
    const double d2 = (2.0 + rm / 256.0) * dr * dr + 4.0 * dg * dg + (2.0 + (255 - rm) / 256.0) * db * db;
    return d2 < 60.0 * 60.0;
}

QColor freeColor(const QString &deviceId, const QColor &asked, const QList<QColor> &taken)
{
    auto isFree = [&taken](const QColor &c) {
        for (const QColor &t : taken)
            if (alike(c, t))
                return false;
        return true;
    };
    if (asked.isValid() && isFree(asked))
        return asked;
    const QColor own = standardColor(deviceId);
    if (isFree(own))
        return own;
    for (const QColor &c : standardColors())
        if (isFree(c))
            return c;
    return own;
}

QColor ownColor(const QString &settingValue, const QString &deviceId)
{
    const QColor c(settingValue);
    return c.isValid() ? c : standardColor(deviceId);
}

} // namespace coop
} // namespace collab
} // namespace qb
