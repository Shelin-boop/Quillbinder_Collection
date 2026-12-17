#include "ui/handwriting/HandLearning.h"

#include "core/crypto/Vault.h"
#include "ui/handwriting/HandwritingSettings.h"

#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace qb {
namespace handwriting {

namespace {

QString dataFolder() { return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation); }

bool writeChecked(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}

constexpr int kMaxWords = 20000, kMaxPairs = 5000, kMaxLength = 40;

// keeps the most used entries when a table grew past its bound
void bound(QHash<QString, int> &h, int most)
{
    if (h.size() <= most)
        return;
    QVector<int> counts;
    counts.reserve(h.size());
    for (int v : std::as_const(h))
        counts << v;
    std::nth_element(counts.begin(), counts.begin() + (counts.size() - most), counts.end());
    const int floor = counts.at(counts.size() - most);
    for (auto it = h.begin(); it != h.end();)
        it = it.value() < floor ? h.erase(it) : std::next(it);
}

} // namespace

// ---------------------------------------------------------------- step 1: the writer's words and mix-ups

WriterHand &WriterHand::instance()
{
    static WriterHand h;
    if (!h.m_loaded) {
        h.m_loaded = true;
        h.load(file());
    }
    return h;
}

QString WriterHand::file() { return dataFolder() + QStringLiteral("/handwriting-hand.json"); }

QList<QPair<QString, QString>> WriterHand::mixups(const QString &read, const QString &corrected)
{
    QList<QPair<QString, QString>> out;
    const QString a = read.left(kMaxLength), b = corrected.left(kMaxLength);
    const int n = int(a.size()), m = int(b.size());
    QVector<int> d((n + 1) * (m + 1));
    auto at = [&](int i, int j) -> int & { return d[i * (m + 1) + j]; };
    for (int i = 0; i <= n; ++i)
        at(i, 0) = i;
    for (int j = 0; j <= m; ++j)
        at(0, j) = j;
    for (int i = 1; i <= n; ++i)
        for (int j = 1; j <= m; ++j)
            at(i, j) = qMin(qMin(at(i - 1, j) + 1, at(i, j - 1) + 1), at(i - 1, j - 1) + (a.at(i - 1) == b.at(j - 1) ? 0 : 1));
    // back from the end: a substitution where the letters differ, a letter missing on one side
    int i = n, j = m;
    while (i > 0 || j > 0) {
        if (i > 0 && j > 0 && at(i, j) == at(i - 1, j - 1) + (a.at(i - 1) == b.at(j - 1) ? 0 : 1)) {
            if (a.at(i - 1) != b.at(j - 1))
                out.prepend({QString(a.at(i - 1)), QString(b.at(j - 1))});
            --i;
            --j;
        } else if (i > 0 && at(i, j) == at(i - 1, j) + 1) {
            out.prepend({QString(a.at(i - 1)), QString()});
            --i;
        } else {
            out.prepend({QString(), QString(b.at(j - 1))});
            --j;
        }
    }
    return out;
}

void WriterHand::learn(const QString &read, const QString &corrected, const QString &line)
{
    // (the same rules as the corrected lines: the switch, and nothing while an encrypted project is open)
    if (!HandwritingConfig::instance().get().learning || vault::active())
        return;
    const QString r = read.trimmed().toLower(), c = corrected.trimmed().toLower();
    if (!r.isEmpty() && !c.isEmpty() && r != c && r.size() <= kMaxLength && c.size() <= kMaxLength)
        for (const auto &p : mixups(r, c))
            m_mix[p.first + QLatin1Char('\t') + p.second] += 1;
    static const QRegularExpression split(QStringLiteral("[^\\p{L}\\p{M}\\p{N}'\\x{2019}-]+"));
    for (const QString &w : line.split(split, Qt::SkipEmptyParts))
        if (w.size() <= kMaxLength)
            m_words[w.toLower()] += 1;
    bound(m_words, kMaxWords);
    bound(m_mix, kMaxPairs);
    save(file());
}

int WriterHand::wordCount(const QString &word) const { return m_words.value(word.toLower()); }

int WriterHand::mixCount(const QString &readPiece, const QString &rightPiece) const
{
    return m_mix.value(readPiece + QLatin1Char('\t') + rightPiece);
}

Word WriterHand::rank(const Word &w) const
{
    if (isEmpty() || w.text.isEmpty())
        return w;
    QStringList cands{w.text};
    for (const QString &a : w.alternatives)
        if (!a.isEmpty() && !cands.contains(a))
            cands << a;
    const int recognized = int(cands.size());
    // made by the writer's known mix-ups: one letter as the writer's hand is usually misread, when that gives one of the writer's words
    const QString lower = w.text.toLower();
    const bool capital = !w.text.isEmpty() && w.text.at(0).isUpper();
    // (the most frequent mix-ups first, in a fixed order: the table's own order differs from run to run)
    QVector<QPair<int, QString>> frequent;
    for (auto it = m_mix.constBegin(); it != m_mix.constEnd(); ++it)
        if (it.value() >= 2)
            frequent << qMakePair(it.value(), it.key());
    std::sort(frequent.begin(), frequent.end(), [](const auto &x, const auto &y) { return x.first != y.first ? x.first > y.first : x.second < y.second; });
    for (const auto &fq : std::as_const(frequent)) {
        if (cands.size() >= recognized + 4)
            break;
        const QString from = fq.second.section(QLatin1Char('\t'), 0, 0), to = fq.second.section(QLatin1Char('\t'), 1, 1);
        if (from.isEmpty())
            continue;
        for (int i = lower.indexOf(from); i >= 0 && cands.size() < recognized + 4; i = lower.indexOf(from, i + 1)) {
            QString c = lower;
            c.replace(i, from.size(), to);
            if (c.isEmpty() || wordCount(c) == 0)
                continue;
            if (capital)
                c[0] = c.at(0).toUpper();
            if (!cands.contains(c))
                cands << c;
        }
    }
    auto score = [&](int index) {
        const QString &c = cands.at(index);
        double s = -0.7 * qMin(index, recognized) + 1.2 * std::log1p(double(wordCount(c)));
        if (index > 0)
            for (const auto &p : mixups(lower, c.toLower())) {
                const int n = mixCount(p.first, p.second);
                s += n > 0 ? 0.9 * std::log1p(double(n)) : -0.5;
            }
        return s;
    };
    QVector<QPair<double, int>> scored;
    for (int i = 0; i < cands.size(); ++i)
        scored << qMakePair(score(i), i);
    std::stable_sort(scored.begin(), scored.end(), [](const auto &x, const auto &y) { return x.first > y.first; });
    int best = scored.first().second;
    // the recognizer's choice is changed only when the writer's own data speak clearly for another reading
    if (best != 0 && scored.first().first - score(0) < 0.75)
        best = 0;
    Word out = w;
    out.text = cands.at(best);
    out.alternatives.clear();
    for (const auto &s : scored)
        if (s.second != best && out.alternatives.size() < 8)
            out.alternatives << cands.at(s.second);
    return out;
}

Result WriterHand::rank(const Result &r) const
{
    if (isEmpty())
        return r;
    Result out = r;
    for (Word &w : out.words)
        w = rank(w);
    return out;
}

void WriterHand::clear()
{
    m_words.clear();
    m_mix.clear();
    QFile::remove(file());
}

bool WriterHand::load(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (o.value(QStringLiteral("version")).toInt() != 1)
        return false;
    m_words.clear();
    m_mix.clear();
    const QJsonObject words = o.value(QStringLiteral("words")).toObject(), mix = o.value(QStringLiteral("mix")).toObject();
    for (auto it = words.constBegin(); it != words.constEnd(); ++it)
        if (it.value().toInt() > 0)
            m_words.insert(it.key(), it.value().toInt());
    for (auto it = mix.constBegin(); it != mix.constEnd(); ++it)
        if (it.value().toInt() > 0 && it.key().contains(QLatin1Char('\t')))
            m_mix.insert(it.key(), it.value().toInt());
    return true;
}

bool WriterHand::save(const QString &path) const
{
    QJsonObject words, mix;
    for (auto it = m_words.constBegin(); it != m_words.constEnd(); ++it)
        words.insert(it.key(), it.value());
    for (auto it = m_mix.constBegin(); it != m_mix.constEnd(); ++it)
        mix.insert(it.key(), it.value());
    const QJsonObject o{{QStringLiteral("version"), 1}, {QStringLiteral("words"), words}, {QStringLiteral("mix"), mix}};
    return writeChecked(path, QJsonDocument(o).toJson(QJsonDocument::Compact));
}

// ---------------------------------------------------------------- the model's last layer (ONNX, protocol buffers)

namespace {

struct PbField {
    quint32 no = 0;
    int wire = 0;
    quint64 value = 0;
    qint64 start = 0, len = 0;      // a length-delimited field's bytes
    qint64 fieldStart = 0, end = 0; // the whole field
};

bool readVarint(const char *d, qint64 &pos, qint64 end, quint64 *v)
{
    quint64 r = 0;
    for (int shift = 0; pos < end && shift < 64; shift += 7) {
        const quint8 b = quint8(d[pos++]);
        r |= quint64(b & 0x7f) << shift;
        if (!(b & 0x80)) {
            *v = r;
            return true;
        }
    }
    return false;
}

bool nextField(const char *d, qint64 &pos, qint64 end, PbField *f)
{
    if (pos >= end)
        return false;
    f->fieldStart = pos;
    quint64 key = 0;
    if (!readVarint(d, pos, end, &key))
        return false;
    f->no = quint32(key >> 3);
    f->wire = int(key & 7);
    switch (f->wire) {
    case 0:
        if (!readVarint(d, pos, end, &f->value))
            return false;
        break;
    case 1:
        pos += 8;
        break;
    case 2: {
        quint64 len = 0;
        if (!readVarint(d, pos, end, &len) || len > quint64(end - pos))
            return false;
        f->start = pos;
        f->len = qint64(len);
        pos += qint64(len);
        break;
    }
    case 5:
        pos += 4;
        break;
    default:
        return false; // (groups: not in an ONNX file)
    }
    f->end = pos;
    return pos <= end;
}

QByteArray varint(quint64 v)
{
    QByteArray out;
    do {
        quint8 b = v & 0x7f;
        v >>= 7;
        if (v)
            b |= 0x80;
        out.append(char(b));
    } while (v);
    return out;
}

QString textOf(const char *d, const PbField &f) { return QString::fromUtf8(d + f.start, int(f.len)); }

struct Node {
    QStringList in, out;
    QString op;
};
struct Init {
    QVector<qint64> dims;
    int type = 0;
    qint64 rawStart = -1, rawLen = 0;
    QVector<float> floats;
};

float floatAt(const char *p)
{
    quint32 u;
    std::memcpy(&u, p, 4);
    u = qFromLittleEndian(u);
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

bool floatsOf(const char *d, const Init &i, qint64 count, QVector<float> *out)
{
    out->resize(count);
    if (i.rawStart >= 0) {
        if (i.rawLen != count * 4)
            return false;
        for (qint64 k = 0; k < count; ++k)
            (*out)[k] = floatAt(d + i.rawStart + 4 * k);
        return true;
    }
    if (i.floats.size() != count)
        return false;
    *out = i.floats;
    return true;
}

} // namespace

bool readHead(const QByteArray &model, int classes, Head *head, QByteArray *withFeatures, QString *why)
{
    auto fail = [why](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    const char *d = model.constData();
    qint64 pos = 0;
    const qint64 end = model.size();
    PbField f, graph;
    bool found = false;
    while (nextField(d, pos, end, &f))
        if (f.no == 7 && f.wire == 2) {
            graph = f;
            found = true;
        }
    if (!found || pos != end)
        return fail(QStringLiteral("no graph"));
    QList<Node> nodes;
    QHash<QString, Init> inits;
    QStringList outputs;
    pos = graph.start;
    const qint64 gend = graph.start + graph.len;
    while (nextField(d, pos, gend, &f)) {
        if (f.wire != 2)
            continue;
        qint64 p = f.start;
        const qint64 e = f.start + f.len;
        PbField g;
        if (f.no == 1) { // NodeProto
            Node n;
            while (nextField(d, p, e, &g)) {
                if (g.wire != 2)
                    continue;
                if (g.no == 1)
                    n.in << textOf(d, g);
                else if (g.no == 2)
                    n.out << textOf(d, g);
                else if (g.no == 4)
                    n.op = textOf(d, g);
            }
            nodes << n;
        } else if (f.no == 5) { // TensorProto
            Init i;
            QString name;
            while (nextField(d, p, e, &g)) {
                if (g.no == 1 && g.wire == 0)
                    i.dims << qint64(g.value);
                else if (g.no == 1 && g.wire == 2) { // packed dims
                    qint64 q = g.start;
                    quint64 v = 0;
                    while (q < g.start + g.len && readVarint(d, q, g.start + g.len, &v))
                        i.dims << qint64(v);
                } else if (g.no == 2 && g.wire == 0)
                    i.type = int(g.value);
                else if (g.no == 4 && g.wire == 2) { // packed float_data
                    for (qint64 q = g.start; q + 4 <= g.start + g.len; q += 4)
                        i.floats << floatAt(d + q);
                } else if (g.no == 4 && g.wire == 5)
                    i.floats << floatAt(d + g.end - 4);
                else if (g.no == 8 && g.wire == 2)
                    name = textOf(d, g);
                else if (g.no == 9 && g.wire == 2) {
                    i.rawStart = g.start;
                    i.rawLen = g.len;
                }
            }
            if (!name.isEmpty())
                inits.insert(name, i);
        } else if (f.no == 12) { // ValueInfoProto of an output
            while (nextField(d, p, e, &g))
                if (g.no == 1 && g.wire == 2)
                    outputs << textOf(d, g);
        }
    }
    if (outputs.isEmpty())
        return fail(QStringLiteral("no output"));
    for (const Node &n : nodes) {
        if (n.op != QLatin1String("MatMul") || n.in.size() != 2 || n.out.isEmpty())
            continue;
        const Init w = inits.value(n.in.at(1));
        if (w.type != 1 || w.dims.size() != 2 || w.dims.at(1) != classes || w.dims.at(0) <= 0 || w.dims.at(0) > 4096)
            continue;
        for (const Node &a : nodes) {
            if (a.op != QLatin1String("Add") || a.in.size() != 2 || !a.in.contains(n.out.first()))
                continue;
            const QString biasName = a.in.at(0) == n.out.first() ? a.in.at(1) : a.in.at(0);
            const Init b = inits.value(biasName);
            if (b.type != 1 || b.dims.size() != 1 || b.dims.at(0) != classes)
                continue;
            Head h;
            h.features = n.in.at(0);
            h.logits = outputs.first();
            h.dim = int(w.dims.at(0));
            h.classes = classes;
            if (!floatsOf(d, w, qint64(h.dim) * classes, &h.weight) || !floatsOf(d, b, classes, &h.bias))
                return fail(QStringLiteral("the layer's weights cannot be read"));
            if (head)
                *head = h;
            if (withFeatures) {
                if (outputs.contains(h.features)) {
                    *withFeatures = model;
                } else {
                    // ValueInfoProto {name, type {tensor_type {elem_type: FLOAT}}}, appended to the graph as output (field 12)
                    const QByteArray name = h.features.toUtf8();
                    QByteArray vi = QByteArray(1, char(0x0A)) + varint(quint64(name.size())) + name + QByteArray::fromHex("12040a020801");
                    QByteArray g = model.mid(graph.start, graph.len);
                    g += char(0x62);
                    g += varint(quint64(vi.size()));
                    g += vi;
                    *withFeatures = model.left(graph.fieldStart) + char(0x3A) + varint(quint64(g.size())) + g + model.mid(graph.end);
                }
            }
            return true;
        }
    }
    return fail(QStringLiteral("no classifier of %1 classes at the end of the model").arg(classes));
}

// ---------------------------------------------------------------- the personal layer

void PersonalLayer::apply(const float *features, int steps, float *logits) const
{
    if (!valid() || steps <= 0)
        return;
    for (int k = 0; k < rows.size(); ++k) {
        const int c = rows.at(k);
        if (c < 0 || c >= classes)
            continue;
        const float *w = weight.constData() + qint64(k) * dim;
        for (int t = 0; t < steps; ++t) {
            const float *ft = features + qint64(t) * dim;
            double z = bias.at(k);
            for (int i = 0; i < dim; ++i)
                z += double(w[i]) * ft[i];
            logits[qint64(c) * steps + t] = float(z);
        }
    }
}

QString PersonalLayer::file() { return dataFolder() + QStringLiteral("/handwriting-layer.bin"); }

QByteArray PersonalLayer::toBytes() const
{
    QByteArray out;
    QDataStream s(&out, QIODevice::WriteOnly);
    s.setVersion(QDataStream::Qt_6_5);
    s << quint32(0x5142484c) << quint32(1) << modelSha << qint32(dim) << qint32(classes) << rows << weight << bias << qint32(lines)
      << errorsBefore << errorsAfter << trainedAt;
    return out;
}

bool PersonalLayer::fromBytes(const QByteArray &bytes, PersonalLayer *out)
{
    QDataStream s(bytes);
    s.setVersion(QDataStream::Qt_6_5);
    quint32 magic = 0, version = 0;
    qint32 dim = 0, classes = 0, lines = 0;
    PersonalLayer l;
    s >> magic >> version;
    if (magic != 0x5142484c || version != 1)
        return false;
    s >> l.modelSha >> dim >> classes >> l.rows >> l.weight >> l.bias >> lines >> l.errorsBefore >> l.errorsAfter >> l.trainedAt;
    l.dim = dim;
    l.classes = classes;
    l.lines = lines;
    if (s.status() != QDataStream::Ok || !l.valid())
        return false;
    if (out)
        *out = l;
    return true;
}

// ---------------------------------------------------------------- training

QVector<int> labelsOf(const QString &text, const Codec &codec)
{
    QVector<int> out;
    const QString t = text.normalized(QString::NormalizationForm_D);
    for (int i = 0; i < t.size();) {
        if (i + 1 < t.size() && t.at(i).isHighSurrogate()) {
            const auto it = codec.label.constFind(t.mid(i, 2));
            if (it != codec.label.constEnd())
                out << it.value();
            i += 2;
            continue;
        }
        const auto it = codec.label.constFind(QString(t.at(i)));
        if (it != codec.label.constEnd())
            out << it.value();
        ++i;
    }
    return out;
}

int greedyErrors(const QVector<float> &logits, int classes, int steps, int blank, const QVector<int> &labels)
{
    QVector<int> read;
    int prev = blank;
    for (int t = 0; t < steps; ++t) {
        int best = 0;
        float bv = logits.at(t);
        for (int c = 1; c < classes; ++c) {
            const float v = logits.at(qint64(c) * steps + t);
            if (v > bv) {
                bv = v;
                best = c;
            }
        }
        if (best != blank && best != prev)
            read << best;
        prev = best;
    }
    // edit distance of the two label sequences
    const int n = int(read.size()), m = int(labels.size());
    QVector<int> row(m + 1), next(m + 1);
    for (int j = 0; j <= m; ++j)
        row[j] = j;
    for (int i = 1; i <= n; ++i) {
        next[0] = i;
        for (int j = 1; j <= m; ++j)
            next[j] = qMin(qMin(row[j] + 1, next[j - 1] + 1), row[j - 1] + (read.at(i - 1) == labels.at(j - 1) ? 0 : 1));
        std::swap(row, next);
    }
    return row[m];
}

namespace {

inline double lse(double a, double b)
{
    if (a == -std::numeric_limits<double>::infinity())
        return b;
    if (b == -std::numeric_limits<double>::infinity())
        return a;
    return a > b ? a + std::log1p(std::exp(b - a)) : b + std::log1p(std::exp(a - b));
}

} // namespace

TrainReport train(const Head &head, const QList<TrainingLine> &lines, int blank, PersonalLayer *out, const std::function<bool()> &stop)
{
    TrainReport rep;
    if (!head.valid()) {
        rep.why = QStringLiteral("the model's last layer is not known");
        return rep;
    }
    const int D = head.dim, C = head.classes;
    constexpr double ninf = -std::numeric_limits<double>::infinity();
    // the lines that can be used: their sizes fit, and their labels fit in their steps (a label repeated needs a blank between)
    QList<const TrainingLine *> usable;
    QSet<int> set{blank};
    for (const TrainingLine &l : lines) {
        if (l.steps <= 0 || l.labels.isEmpty() || l.features.size() != qsizetype(l.steps) * D || l.logits.size() != qsizetype(l.steps) * C)
            continue;
        int need = int(l.labels.size());
        bool ok = true;
        for (int i = 0; i < l.labels.size(); ++i) {
            ok = ok && l.labels.at(i) >= 0 && l.labels.at(i) < C && l.labels.at(i) != blank;
            if (i > 0 && l.labels.at(i) == l.labels.at(i - 1))
                ++need;
        }
        if (!ok || need > l.steps)
            continue;
        usable << &l;
        for (int lab : l.labels)
            set.insert(lab);
    }
    if (usable.size() < 20) {
        rep.why = QStringLiteral("too few lines that can be used (%1)").arg(usable.size());
        return rep;
    }
    QVector<int> rows(set.begin(), set.end());
    std::sort(rows.begin(), rows.end());
    const int K = int(rows.size());
    QHash<int, int> rowOf;
    for (int k = 0; k < K; ++k)
        rowOf.insert(rows.at(k), k);
    QList<int> trainIdx, heldIdx;
    for (int i = 0; i < usable.size(); ++i)
        (i % 10 == 9 ? heldIdx : trainIdx) << i;
    rep.trainLines = int(trainIdx.size());
    rep.heldLines = int(heldIdx.size());
    // the model's own rows, where the training starts and what it is pulled back to
    QVector<double> W0(qsizetype(K) * D), b0(K);
    for (int k = 0; k < K; ++k) {
        for (int i = 0; i < D; ++i)
            W0[qsizetype(k) * D + i] = head.weight.at(qsizetype(i) * C + rows.at(k));
        b0[k] = head.bias.at(rows.at(k));
    }
    QVector<double> W = W0, b = b0;
    QVector<double> mW(W.size(), 0), vW(W.size(), 0), mb(K, 0), vb(K, 0);
    // the classes outside the rows keep the model's logits: their log-sum-exp per step, once
    QVector<QVector<double>> other(usable.size());
    for (int li = 0; li < usable.size(); ++li) {
        const TrainingLine &l = *usable.at(li);
        QVector<double> &o = other[li];
        o.resize(l.steps);
        for (int t = 0; t < l.steps; ++t) {
            double acc = ninf;
            for (int c = 0; c < C; ++c)
                if (!rowOf.contains(c))
                    acc = lse(acc, l.logits.at(qint64(c) * l.steps + t));
            o[t] = acc;
        }
    }
    constexpr int kEpochs = 15;
    constexpr double kRate = 1e-3, kPull = 1e-4, kB1 = 0.9, kB2 = 0.999, kEps = 1e-8;
    qint64 stepNo = 0;
    QRandomGenerator rng(1234567);
    QVector<double> z, lp, alpha, beta, grad;
    QVector<double> gW(W.size()), gb(K);
    for (int epoch = 0; epoch < kEpochs; ++epoch) {
        QList<int> order = trainIdx;
        for (int i = int(order.size()) - 1; i > 0; --i)
            order.swapItemsAt(i, int(rng.bounded(i + 1)));
        for (int li : order) {
            if (stop && stop()) {
                rep.why = QStringLiteral("stopped");
                return rep;
            }
            const TrainingLine &l = *usable.at(li);
            const int T = l.steps;
            const float *F = l.features.constData();
            // the rows' logits and every class's log-probability among all classes
            z.resize(qsizetype(K) * T);
            lp.resize(qsizetype(K) * T);
            for (int k = 0; k < K; ++k) {
                const double *w = W.constData() + qsizetype(k) * D;
                for (int t = 0; t < T; ++t) {
                    double acc = b[k];
                    const float *ft = F + qsizetype(t) * D;
                    for (int i = 0; i < D; ++i)
                        acc += w[i] * ft[i];
                    z[qsizetype(k) * T + t] = acc;
                }
            }
            for (int t = 0; t < T; ++t) {
                double total = other[li].at(t);
                for (int k = 0; k < K; ++k)
                    total = lse(total, z[qsizetype(k) * T + t]);
                for (int k = 0; k < K; ++k)
                    lp[qsizetype(k) * T + t] = z[qsizetype(k) * T + t] - total;
            }
            // CTC: the labels with blanks between and around them, forward and backward in log space
            const int L = int(l.labels.size()), S = 2 * L + 1;
            QVector<int> er(S);
            for (int s = 0; s < S; ++s)
                er[s] = rowOf.value(s % 2 == 0 ? blank : l.labels.at(s / 2));
            auto emit_ = [&](int s, int t) { return lp[qsizetype(er[s]) * T + t]; };
            auto same = [&](int s, int s2) { return s % 2 == 0 || s2 < 0 || s2 >= S || er[s] == er[s2]; };
            alpha.fill(ninf, qsizetype(T) * S);
            beta.fill(ninf, qsizetype(T) * S);
            alpha[0] = emit_(0, 0);
            if (S > 1)
                alpha[1] = emit_(1, 0);
            for (int t = 1; t < T; ++t)
                for (int s = 0; s < S; ++s) {
                    double a = alpha[qsizetype(t - 1) * S + s];
                    if (s > 0)
                        a = lse(a, alpha[qsizetype(t - 1) * S + s - 1]);
                    if (s > 1 && !same(s, s - 2))
                        a = lse(a, alpha[qsizetype(t - 1) * S + s - 2]);
                    alpha[qsizetype(t) * S + s] = a == ninf ? ninf : a + emit_(s, t);
                }
            beta[qsizetype(T - 1) * S + S - 1] = emit_(S - 1, T - 1);
            if (S > 1)
                beta[qsizetype(T - 1) * S + S - 2] = emit_(S - 2, T - 1);
            for (int t = T - 2; t >= 0; --t)
                for (int s = 0; s < S; ++s) {
                    double v = beta[qsizetype(t + 1) * S + s];
                    if (s < S - 1)
                        v = lse(v, beta[qsizetype(t + 1) * S + s + 1]);
                    if (s < S - 2 && !same(s, s + 2))
                        v = lse(v, beta[qsizetype(t + 1) * S + s + 2]);
                    beta[qsizetype(t) * S + s] = v == ninf ? ninf : v + emit_(s, t);
                }
            double logP = alpha[qsizetype(T - 1) * S + S - 1];
            if (S > 1)
                logP = lse(logP, alpha[qsizetype(T - 1) * S + S - 2]);
            if (!std::isfinite(logP))
                continue;
            // d(-log P)/dz for the rows: their probability minus their share of the paths
            grad.fill(0.0, qsizetype(K) * T);
            for (int t = 0; t < T; ++t)
                for (int s = 0; s < S; ++s) {
                    const double ab = alpha[qsizetype(t) * S + s] + beta[qsizetype(t) * S + s];
                    if (ab == ninf)
                        continue;
                    grad[qsizetype(er[s]) * T + t] -= std::exp(ab - emit_(s, t) - logP);
                }
            for (int k = 0; k < K; ++k)
                for (int t = 0; t < T; ++t)
                    grad[qsizetype(k) * T + t] += std::exp(lp[qsizetype(k) * T + t]);
            std::fill(gW.begin(), gW.end(), 0.0);
            std::fill(gb.begin(), gb.end(), 0.0);
            for (int k = 0; k < K; ++k) {
                double *g = gW.data() + qsizetype(k) * D;
                for (int t = 0; t < T; ++t) {
                    const double gz = grad[qsizetype(k) * T + t] / T;
                    if (gz == 0)
                        continue;
                    gb[k] += gz;
                    const float *ft = F + qsizetype(t) * D;
                    for (int i = 0; i < D; ++i)
                        g[i] += gz * ft[i];
                }
            }
            // Adam, with a pull back to the model's own weights
            ++stepNo;
            const double c1 = 1 - std::pow(kB1, double(stepNo)), c2 = 1 - std::pow(kB2, double(stepNo));
            for (qsizetype j = 0; j < W.size(); ++j) {
                const double g = gW[j] + kPull * (W[j] - W0[j]);
                mW[j] = kB1 * mW[j] + (1 - kB1) * g;
                vW[j] = kB2 * vW[j] + (1 - kB2) * g * g;
                W[j] -= kRate * (mW[j] / c1) / (std::sqrt(vW[j] / c2) + kEps);
            }
            for (int k = 0; k < K; ++k) {
                const double g = gb[k] + kPull * (b[k] - b0[k]);
                mb[k] = kB1 * mb[k] + (1 - kB1) * g;
                vb[k] = kB2 * vb[k] + (1 - kB2) * g * g;
                b[k] -= kRate * (mb[k] / c1) / (std::sqrt(vb[k] / c2) + kEps);
            }
        }
    }
    // the rows as a layer
    PersonalLayer layer;
    layer.dim = D;
    layer.classes = C;
    layer.rows = rows;
    layer.weight.resize(qsizetype(K) * D);
    layer.bias.resize(K);
    for (qsizetype j = 0; j < W.size(); ++j)
        layer.weight[j] = float(W[j]);
    for (int k = 0; k < K; ++k)
        layer.bias[k] = float(b[k]);
    // the held-back lines: the model's own rows against the new ones
    qint64 chars = 0, before = 0, after = 0;
    for (int li : heldIdx) {
        const TrainingLine &l = *usable.at(li);
        chars += l.labels.size();
        before += greedyErrors(l.logits, C, l.steps, blank, l.labels);
        QVector<float> mine = l.logits;
        layer.apply(l.features.constData(), l.steps, mine.data());
        after += greedyErrors(mine, C, l.steps, blank, l.labels);
    }
    rep.errorsBefore = chars ? double(before) / chars : 0;
    rep.errorsAfter = chars ? double(after) / chars : 0;
    rep.used = chars > 0 && after < before;
    layer.errorsBefore = rep.errorsBefore;
    layer.errorsAfter = rep.errorsAfter;
    if (!rep.used)
        rep.why = QStringLiteral("the held-back lines were not read better (%1 against %2 errors)").arg(after).arg(before);
    if (out)
        *out = layer;
    return rep;
}

} // namespace handwriting
} // namespace qb
