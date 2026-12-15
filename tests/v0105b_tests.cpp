// 0.105.0 (item 251): Handwriting learns every writer's hand (ui/handwriting/HandLearning.h). Exit code = number of failed checks.
//   - step 1: the writer's words and letter mix-ups (alignment, learning, ranking, the switch, the file, Delete)
//   - step 2: the model's last layer read from an ONNX file made here, the writer's rows (apply, file), the training (CTC, Adam) on a
//     made-up model and writer whose letter the model misreads, the held-back lines, the stop
//   - with the real model (QB_HW_MODELS: a folder with ppocrv6-small.onnx and ppocrv6-small-codec.json, and the ONNX Runtime pack):
//     the copy with the features opens, the writer's rows equal to the model's read the same, a training on drawn lines runs
//
//   xvfb-run -a ./qb_v0105b_tests /tmp/shots
#include "engine_names.h"
#include "ui/AppSettings.h"
#include "ui/handwriting/HandLearning.h"
#include "ui/handwriting/HandwritingPage.h"
#include "ui/handwriting/HandwritingSettings.h"
#include "ui/handwriting/LearningStore.h"
#include "ui/handwriting/OnnxRecognizer.h"
#include "ui/handwriting/Recognizer.h"
#include "ui/handwriting/WordLayer.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPainter>
#include <QRandomGenerator>
#include <QSettings>
#include <QTemporaryDir>
#include <QtEndian>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace qb;
using namespace qb::handwriting;

static int failures = 0;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(1500)));
    }
    std::fflush(stdout);
}

// ------------------------------------------------------------------ step 1
static void writersWords()
{
    std::printf("== 251, step 1: the writer's words and letter mix-ups\n");
    using P = QPair<QString, QString>;
    check(WriterHand::mixups(QStringLiteral("cot"), QStringLiteral("cat")) == QList<P>{P(QStringLiteral("o"), QStringLiteral("a"))},
          QStringLiteral("\"cot\" corrected to \"cat\": o was read where a was written"));
    check(WriterHand::mixups(QStringLiteral("helo"), QStringLiteral("hello")) == QList<P>{P(QString(), QStringLiteral("l"))}
              && WriterHand::mixups(QStringLiteral("hello"), QStringLiteral("helo")) == QList<P>{P(QStringLiteral("l"), QString())},
          QStringLiteral("a letter missing on one side"));
    WriterHand &h = WriterHand::instance();
    h.clear();
    check(h.isEmpty(), QStringLiteral("(nothing learned at first)"));
    Word w;
    w.text = QStringLiteral("cot");
    w.alternatives = {QStringLiteral("cut")};
    check(h.rank(w).text == QLatin1String("cot"), QStringLiteral("nothing learned: the recognizer's choice stays"));
    HandwritingSettings s = HandwritingConfig::instance().get();
    s.learning = false;
    HandwritingConfig::instance().set(s);
    h.learn(QStringLiteral("cot"), QStringLiteral("cat"), QStringLiteral("the cat sat"));
    check(h.isEmpty(), QStringLiteral("learning switched off: nothing is learned"));
    s.learning = true;
    HandwritingConfig::instance().set(s);
    h.learn(QStringLiteral("cot"), QStringLiteral("cat"), QStringLiteral("The cat sat on the mat"));
    h.learn(QStringLiteral("mot"), QStringLiteral("mat"), QStringLiteral("The cat sat on the mat"));
    check(h.mixCount(QStringLiteral("o"), QStringLiteral("a")) == 2 && h.wordCount(QStringLiteral("cat")) == 2 && h.wordCount(QStringLiteral("THE")) == 4,
          QStringLiteral("the mix-up and the line's words are counted (lower case)"));
    check(QFileInfo::exists(WriterHand::file()), QStringLiteral("kept in a file on this device"), WriterHand::file());
    const Word r1 = h.rank(w);
    check(r1.text == QLatin1String("cat") && r1.alternatives.contains(QStringLiteral("cot")),
          QStringLiteral("a new \"cot\": \"cat\" comes first (one of the writer's words, by the writer's mix-up); \"cot\" stays an alternative"),
          r1.text + QStringLiteral(" | ") + r1.alternatives.join(QLatin1Char(',')));
    Word cap;
    cap.text = QStringLiteral("Cot");
    check(h.rank(cap).text == QLatin1String("Cat"), QStringLiteral("... with a capital letter, as it was written"), h.rank(cap).text);
    Word other;
    other.text = QStringLiteral("dog");
    other.alternatives = {QStringLiteral("dag")};
    check(h.rank(other).text == QLatin1String("dog"), QStringLiteral("a reading the writer's data say nothing clear about stays"),
          h.rank(other).text);
    Result res;
    res.ok = true;
    res.words = {w, other};
    const Result rr = h.rank(res);
    check(rr.words.size() == 2 && rr.words.at(0).text == QLatin1String("cat") && rr.words.at(1).text == QLatin1String("dog"),
          QStringLiteral("a line's words in their order, each ranked"));
    WriterHand again;
    check(again.load(WriterHand::file()) && again.mixCount(QStringLiteral("o"), QStringLiteral("a")) == 2, QStringLiteral("read back from its file"));
    // Delete the Kept Lines takes it too
    LearningStore::removeAll();
    check(h.isEmpty() && !QFileInfo::exists(WriterHand::file()), QStringLiteral("Delete the Kept Lines forgets the words and mix-ups too"));
}

// ------------------------------------------------------------------ an ONNX file made here
namespace {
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
QByteArray field(int no, const QByteArray &bytes) { return varint(quint64(no) << 3 | 2) + varint(quint64(bytes.size())) + bytes; }
QByteArray fieldInt(int no, quint64 v) { return varint(quint64(no) << 3) + varint(v); }
QByteArray node(const QString &op, const QStringList &in, const QStringList &out)
{
    QByteArray b;
    for (const QString &i : in)
        b += field(1, i.toUtf8());
    for (const QString &o : out)
        b += field(2, o.toUtf8());
    b += field(4, op.toUtf8());
    return b;
}
QByteArray tensor(const QString &name, const QVector<qint64> &dims, const QVector<float> &data)
{
    QByteArray b;
    for (qint64 d : dims)
        b += fieldInt(1, quint64(d));
    b += fieldInt(2, 1);
    QByteArray raw(int(data.size()) * 4, 0);
    for (int i = 0; i < data.size(); ++i) {
        quint32 u;
        std::memcpy(&u, &data[i], 4);
        qToLittleEndian(u, raw.data() + 4 * i);
    }
    b += field(8, name.toUtf8());
    b += field(9, raw);
    return b;
}
QStringList outputsOf(const QByteArray &model)
{
    // the graph (field 7) and its outputs (field 12), read with the same few rules
    QStringList out;
    auto readVar = [](const QByteArray &b, int &p, quint64 *v) {
        quint64 r = 0;
        for (int s = 0; p < b.size() && s < 64; s += 7) {
            const quint8 c = quint8(b[p++]);
            r |= quint64(c & 0x7f) << s;
            if (!(c & 0x80)) {
                *v = r;
                return true;
            }
        }
        return false;
    };
    std::function<void(const QByteArray &, int)> walk = [&](const QByteArray &b, int level) {
        int p = 0;
        while (p < b.size()) {
            quint64 key = 0, v = 0;
            if (!readVar(b, p, &key))
                return;
            const int no = int(key >> 3), wt = int(key & 7);
            if (wt == 0) {
                readVar(b, p, &v);
            } else if (wt == 2) {
                readVar(b, p, &v);
                const QByteArray inner = b.mid(p, int(v));
                p += int(v);
                if (level == 0 && no == 7)
                    walk(inner, 1);
                else if (level == 1 && no == 12)
                    walk(inner, 2);
                else if (level == 2 && no == 1)
                    out << QString::fromUtf8(inner);
            } else {
                return;
            }
        }
    };
    walk(model, 0);
    return out;
}
} // namespace

static void modelsHead()
{
    std::printf("== 251, step 2: the model's last layer\n");
    const QVector<float> W = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}; // [3, 4]
    const QVector<float> B = {0.5f, -0.5f, 1.5f, -1.5f};
    QByteArray graph;
    graph += field(1, node(QStringLiteral("Relu"), {QStringLiteral("input")}, {QStringLiteral("feat")}));
    graph += field(1, node(QStringLiteral("MatMul"), {QStringLiteral("feat"), QStringLiteral("W")}, {QStringLiteral("m")}));
    graph += field(1, node(QStringLiteral("Add"), {QStringLiteral("B"), QStringLiteral("m")}, {QStringLiteral("logits")}));
    graph += field(5, tensor(QStringLiteral("W"), {3, 4}, W));
    graph += field(5, tensor(QStringLiteral("B"), {4}, B));
    graph += field(12, field(1, QByteArrayLiteral("logits")));
    const QByteArray model = fieldInt(1, 8) + field(7, graph) + field(8, fieldInt(2, 17));
    Head head;
    QByteArray with;
    QString why;
    check(readHead(model, 4, &head, &with, &why) && head.dim == 3 && head.classes == 4 && head.weight == W && head.bias == B
              && head.features == QLatin1String("feat") && head.logits == QLatin1String("logits"),
          QStringLiteral("the classifier at the end is found: its input, its weights, its bias"), why);
    check(outputsOf(with) == QStringList{QStringLiteral("logits"), QStringLiteral("feat")} && with.startsWith(fieldInt(1, 8)) && with.endsWith(field(8, fieldInt(2, 17))),
          QStringLiteral("the copy has the features as a second output; the rest of the file is as it was"), outputsOf(with).join(QLatin1Char(',')));
    check(!readHead(model, 5, &head, &with, &why), QStringLiteral("a model with another number of classes: not this layer"), why);
    check(!readHead(model.left(model.size() - 7), 4, &head, &with, &why), QStringLiteral("a damaged file: refused"), why);
    // the writer's rows
    PersonalLayer l;
    l.dim = 3;
    l.classes = 4;
    l.rows = {2};
    l.weight = {1, 0, 0};
    l.bias = {0.25f};
    const float features[6] = {2, 0, 0, 3, 0, 0}; // two steps
    float logits[8] = {0, 0, 0, 0, 0, 0, 0, 0};   // 4 x 2
    l.apply(features, 2, logits);
    check(logits[4] == 2.25f && logits[5] == 3.25f && logits[0] == 0 && logits[6] == 0, QStringLiteral("the rows replace only their classes' logits"));
    l.modelSha = QByteArrayLiteral("abc");
    PersonalLayer back;
    check(PersonalLayer::fromBytes(l.toBytes(), &back) && back.rows == l.rows && back.weight == l.weight && back.modelSha == l.modelSha,
          QStringLiteral("written and read back"));
    check(!PersonalLayer::fromBytes(QByteArrayLiteral("nonsense"), &back), QStringLiteral("other bytes are refused"));
    // labels
    Codec codec;
    codec.classes = 6;
    codec.blank = 0;
    codec.label = {{QStringLiteral("a"), 1}, {QStringLiteral("b"), 2}, {QStringLiteral(" "), 3}, {QStringLiteral("̈"), 4}};
    codec.text = {{1, QStringLiteral("a")}, {2, QStringLiteral("b")}, {3, QStringLiteral(" ")}, {4, QStringLiteral("̈")}};
    check(labelsOf(QStringLiteral("ä b?"), codec) == QVector<int>({1, 4, 3, 2}), QStringLiteral("labels: decomposed (the dots a label of their own), unknown left out"));
}

// ------------------------------------------------------------------ the training on a made-up writer
static void training()
{
    std::printf("== 251, step 2: the training\n");
    // a model of 5 classes (0 blank, 1 to 4 letters) on 6 features: feature i is class i; feature 5 means nothing to it
    constexpr int D = 6, C = 5;
    Head head;
    head.dim = D;
    head.classes = C;
    head.weight.fill(0.0f, D * C);
    for (int c = 0; c < C; ++c)
        head.weight[c * C + c] = 2.0f; // (row d of the [dim, classes] matrix: feature d to class d)
    head.bias.fill(0.0f, C);
    head.features = QStringLiteral("f");
    // the writer's "2" looks to the model like a "1", with a little of feature 5
    auto lineOf = [&](const QVector<int> &labels, quint32 seed) {
        QRandomGenerator rng(seed);
        TrainingLine l;
        QVector<QVector<float>> steps;
        auto frame = [&](int cls, bool writersTwo) {
            QVector<float> f(D, 0.0f);
            for (float &x : f)
                x = float(rng.generateDouble() * 0.1);
            f[writersTwo ? 1 : cls] += writersTwo ? 0.5f : 1.0f;
            if (writersTwo)
                f[5] += 1.0f;
            steps << f;
        };
        for (int lab : labels) {
            frame(lab, lab == 2);
            frame(lab, lab == 2);
            frame(0, false);
        }
        l.steps = int(steps.size());
        for (const auto &f : steps)
            l.features += f;
        l.logits.fill(0.0f, C * l.steps);
        for (int t = 0; t < l.steps; ++t)
            for (int c = 0; c < C; ++c) {
                double z = head.bias[c];
                for (int i = 0; i < D; ++i)
                    z += head.weight[i * C + c] * l.features[t * D + i];
                l.logits[c * l.steps + t] = float(z);
            }
        l.labels = labels;
        return l;
    };
    QList<TrainingLine> lines;
    QRandomGenerator pick(42);
    for (int i = 0; i < 160; ++i) { // (about as many as the program waits for: 150)
        QVector<int> labels;
        for (int k = 0; k < 6; ++k)
            labels << 1 + int(pick.bounded(4));
        lines << lineOf(labels, 1000 + i);
    }
    const int before = greedyErrors(lines.first().logits, C, lines.first().steps, 0, lines.first().labels);
    check(lines.first().labels.contains(2) ? before > 0 : true, QStringLiteral("(the model misreads the writer's 2)"));
    PersonalLayer layer;
    const TrainReport rep = train(head, lines, 0, &layer);
    check(rep.trainLines == 144 && rep.heldLines == 16, QStringLiteral("nine lines of ten train, the tenth is kept back"),
          QStringLiteral("%1 / %2").arg(rep.trainLines).arg(rep.heldLines));
    check(rep.used && rep.errorsAfter < rep.errorsBefore && rep.errorsAfter < 0.05,
          QStringLiteral("the trained rows read the held-back lines better (the writer's 2 is read as 2)"),
          QStringLiteral("%1 -> %2 %3").arg(rep.errorsBefore, 0, 'f', 3).arg(rep.errorsAfter, 0, 'f', 3).arg(rep.why));
    check(layer.valid() && layer.rows == QVector<int>({0, 1, 2, 3, 4}), QStringLiteral("the rows of the letters used and the blank"));
    // a writer whose hand the model reads well: nothing to gain, nothing used
    QList<TrainingLine> clean;
    for (int i = 0; i < 40; ++i) {
        TrainingLine l = lineOf({1, 3, 4, 1}, 5000 + i);
        clean << l;
    }
    const TrainReport same = train(head, clean, 0, &layer);
    check(!same.used && same.errorsBefore == 0, QStringLiteral("a hand the model reads without errors: the new rows are not used"), same.why);
    // the page says whether the recognizer is trained for this hand (the writer's rows are kept)
    {
        QDir().mkpath(QFileInfo(PersonalLayer::file()).absolutePath());
        QFile f(PersonalLayer::file());
        const bool written = f.open(QIODevice::WriteOnly) && f.write(layer.toBytes()) > 0;
        f.close();
        HandwritingPage page;
        QLabel *learned = page.findChild<QLabel *>(QStringLiteral("hwLearned"));
        const QString with = learned ? learned->text() : QString();
        QFile::remove(PersonalLayer::file());
        HandwritingPage again;
        QLabel *learned2 = again.findChild<QLabel *>(QStringLiteral("hwLearned"));
        const QString without = learned2 ? learned2->text() : QString();
        check(written && with.contains(QLatin1String("trained for your hand")) && !without.contains(QLatin1String("trained")),
              QStringLiteral("File > Options > Handwriting says when the recognizer is trained for the writer's hand"), with + QStringLiteral(" | ") + without);
    }
    // too few lines, and a stop
    const TrainReport few = train(head, lines.mid(0, 10), 0, &layer);
    check(!few.used && !few.why.isEmpty(), QStringLiteral("too few lines: nothing trained"), few.why);
    int calls = 0;
    const TrainReport stopped = train(head, lines, 0, &layer, [&] { return ++calls > 5; });
    check(!stopped.used && stopped.why == QLatin1String("stopped"), QStringLiteral("a stop ends it: nothing used"));
}

// ------------------------------------------------------------------ the real model
static void brushWriters(OnnxRecognizer &rec, const QString &json);
static void realModel(const QString &models, const QString &family)
{
    std::printf("== 251 with the real model\n");
    const QString runtime = QStringLiteral(QB_TEST_BUILD_DIR) + QStringLiteral("/onnxruntime/lib/" QB_TEST_ORT "");
    OnnxRecognizer::SourceProvider provider = [models, runtime](const QStringList &) {
        OnnxRecognizer::Sources s;
        s.runtimeLibrary = runtime;
        s.model = models + QStringLiteral("/ppocrv6-small.onnx");
        s.codec = models + QStringLiteral("/ppocrv6-small-codec.json");
        return s;
    };
    OnnxRecognizer rec(nullptr, nullptr, provider);
    rec.setWordLayer(false);
    // (Windows 0.106.0: the program's recognizer is the current one, and Delete the Kept Lines lets go of the current one's rows; this
    // test's was not current, so its rows stayed. Why Linux passed is not known: a guess, its training on the drawn lines was not used)
    Recognizer::setCurrent(&rec);
    auto draw = [&](const QString &text) {
        QFont f(family, 28);
        const QFontMetrics fm(f);
        QImage img(fm.horizontalAdvance(text) + 40, fm.height() + 20, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        p.setFont(f);
        p.setPen(Qt::black);
        p.drawText(20, 10 + fm.ascent(), text);
        return img;
    };
    Request req;
    req.picture = draw(QStringLiteral("The writer keeps a diary"));
    req.languages = {QStringLiteral("en")};
    const Result first = rec.readNow(req);
    check(first.ok && rec.hasFeatures(), QStringLiteral("the model's copy with the features opens and reads"), first.error + QStringLiteral(" | ") + first.text());
    // lines kept as corrected lines: the training reads them all
    const QStringList texts = {QStringLiteral("morning light on the harbour"), QStringLiteral("seven boats and a lighthouse"),
                               QStringLiteral("the keeper writes every night"), QStringLiteral("a gull circles over the pier"),
                               QStringLiteral("letters arrive on thursday")};
    HandwritingSettings s = HandwritingConfig::instance().get();
    s.learning = true;
    HandwritingConfig::instance().set(s);
    for (int i = 0; i < kTrainFrom + 10; ++i)
        LearningStore::add(draw(texts.at(i % texts.size())), texts.at(i % texts.size()));
    const TrainReport rep = rec.trainNow();
    check(rep.trainLines >= kTrainFrom - 10 && rep.heldLines >= 10 && std::isfinite(rep.errorsBefore) && std::isfinite(rep.errorsAfter),
          QStringLiteral("a training on %1 drawn lines runs to its end").arg(kTrainFrom + 10),
          QStringLiteral("%1 / %2, %3 -> %4 %5").arg(rep.trainLines).arg(rep.heldLines).arg(rep.errorsBefore, 0, 'f', 3).arg(rep.errorsAfter, 0, 'f', 3).arg(rep.why));
    std::printf("      (errors per character on the held-back lines: %.3f with the model's rows, %.3f with the trained ones: %s)\n",
                rep.errorsBefore, rep.errorsAfter, rep.used ? "used" : "not used");
    check(rec.hasPersonalLayer() == rep.used && QFileInfo::exists(PersonalLayer::file()) == rep.used,
          QStringLiteral("the trained rows are kept and used only when they read better"));
    const Result again = rec.readNow(req);
    check(again.ok, QStringLiteral("the line reads again after the training"), again.error + QStringLiteral(" | ") + again.text());
    QStringList left;
    LearningStore::removeAll(&left);
    check(!rec.hasPersonalLayer() && !QFileInfo::exists(PersonalLayer::file()), QStringLiteral("Delete the Kept Lines: the rows go too"),
          QStringLiteral("rows in use %1, file there %2, left: %3").arg(rec.hasPersonalLayer()).arg(QFileInfo::exists(PersonalLayer::file()))
              .arg(left.join(QLatin1String(", "))));   // (Windows 0.106.0: what stayed, for the real-model run there)
    if (!qEnvironmentVariableIsEmpty("QB_HW_BRUSH"))
        brushWriters(rec, qEnvironmentVariable("QB_HW_BRUSH"));
    else
        std::printf("SKIPPED  276: no writers' lines (QB_HW_BRUSH: tools/brush-lines.py fetch)\n");
}

// rc8 (item 276): the learning on real writers' lines: BRUSH (Brown University Stylus Handwriting; for research only), downloaded by the
// test (tools/brush-lines.py fetch, QB_HW_BRUSH names its JSON; never in the repository or a package). Each writer's lines, drawn from
// their pen strokes, are kept as corrected lines; the training reads nine of ten and keeps the tenth back. Measured per writer: the
// errors per character on the held-back lines with the model's rows and with the trained ones; the trained rows must be used exactly
// when they read better.
static QImage drawStrokes(const QJsonArray &strokes)
{
    QRectF box;
    for (const QJsonValue &s : strokes)
        for (const QJsonValue &p : s.toArray()) {
            const QJsonArray xy = p.toArray();
            const QPointF pt(xy.at(0).toDouble(), xy.at(1).toDouble());
            box = box.isNull() ? QRectF(pt, QSizeF(0.01, 0.01)) : box.united(QRectF(pt, QSizeF(0.01, 0.01)));
        }
    const double scale = box.height() > 0 ? 44.0 / box.height() : 1.0;
    QImage img(int(box.width() * scale) + 40, 44 + 32, QImage::Format_RGB32);
    img.fill(Qt::white);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(Qt::black, 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    for (const QJsonValue &s : strokes) {
        QPolygonF line;
        for (const QJsonValue &pt : s.toArray()) {
            const QJsonArray xy = pt.toArray();
            line << QPointF(20 + (xy.at(0).toDouble() - box.left()) * scale, 16 + (xy.at(1).toDouble() - box.top()) * scale);
        }
        if (line.size() == 1)
            p.drawPoint(line.first());
        else
            p.drawPolyline(line);
    }
    return img;
}

static void brushWriters(OnnxRecognizer &rec, const QString &json)
{
    std::printf("== 276 the learning on real writers' lines (BRUSH)\n");
    QFile f(json);
    const QJsonObject all = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    const QJsonObject writers = all.value(QStringLiteral("writers")).toObject();
    check(!writers.isEmpty(), QStringLiteral("276: the writers' lines are there"), json);
    const int most = qEnvironmentVariableIsSet("QB_HW_BRUSH_WRITERS") ? qEnvironmentVariableIntValue("QB_HW_BRUSH_WRITERS") : 4;
    QStringList rows;
    int trained = 0, used = 0, ruleKept = 0;
    double gainSum = 0;
    bool first = true;
    for (const QString &w : writers.keys().mid(0, most)) {
        const QJsonArray lines = writers.value(w).toArray();
        LearningStore::removeAll();
        for (const QJsonValue &v : lines) {
            const QJsonObject l = v.toObject();
            const QImage img = drawStrokes(l.value(QStringLiteral("strokes")).toArray());
            if (first) {
                img.save(QStringLiteral("/tmp/brush-first-line.png"));
                first = false;
            }
            LearningStore::add(img, l.value(QStringLiteral("text")).toString());
        }
        QElapsedTimer t;
        t.start();
        const TrainReport rep = rec.trainNow();
        const bool ran = rep.trainLines > 0 && rep.heldLines > 0 && std::isfinite(rep.errorsBefore) && std::isfinite(rep.errorsAfter);
        trained += ran;
        used += rep.used;
        ruleKept += rep.used == (ran && rep.errorsAfter < rep.errorsBefore) && rec.hasPersonalLayer() == rep.used;
        if (ran)
            gainSum += rep.errorsBefore - rep.errorsAfter;
        rows << QStringLiteral("writer %1: %2 lines (%3 train, %4 held back), errors per character %5 -> %6, %7, %8 s%9")
                    .arg(w).arg(lines.size()).arg(rep.trainLines).arg(rep.heldLines).arg(rep.errorsBefore, 0, 'f', 3).arg(rep.errorsAfter, 0, 'f', 3)
                    .arg(rep.used ? QStringLiteral("used") : QStringLiteral("not used")).arg(t.elapsed() / 1000)
                    .arg(rep.why.isEmpty() ? QString() : QStringLiteral(" (") + rep.why + QLatin1Char(')'));
        std::printf("      %s\n", qPrintable(rows.last()));
    }
    const int n = qMin(most, int(writers.size()));
    check(n > 0 && trained == n, QStringLiteral("276: the training runs to its end for each of %1 writers").arg(n), rows.join(QLatin1String(" | ")));
    check(n > 0 && ruleKept == n, QStringLiteral("276: the trained rows are used exactly when they read the held-back lines better"), rows.join(QLatin1String(" | ")));
    std::printf("      (276: the trained rows are used for %d of %d writers; the mean gain is %.3f errors per character)\n", used, n, n ? gainSum / n : 0.0);
    LearningStore::removeAll();
}

int main(int argc, char **argv)
{
#ifdef Q_OS_WIN
    setvbuf(stdout, nullptr, _IONBF, 0);   // (Windows 0.106.0: MSVC refuses a line buffer of size 0 and ends the program, 0xC0000409)
#else
    setvbuf(stdout, nullptr, _IOLBF, 0);
#endif
    QTemporaryDir tmp;
    const QString home = tmp.path() + QLatin1String("/h");
    QDir().mkpath(home);
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + QLatin1String("/.config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home + QLatin1String("/.local/share")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("Quillbinder"));
    QCoreApplication::setApplicationName(QStringLiteral("Quillbinder"));
    QApplication app(argc, argv);
    writersWords();
    modelsHead();
    training();
    const QString models = qEnvironmentVariable("QB_HW_MODELS", QStringLiteral("/home/claude/work/hw-models"));
    const QString runtime = QStringLiteral(QB_TEST_BUILD_DIR) + QStringLiteral("/onnxruntime/lib/" QB_TEST_ORT "");
    if (!QFileInfo::exists(models + QStringLiteral("/ppocrv6-small.onnx")) || !QFileInfo::exists(models + QStringLiteral("/ppocrv6-small-codec.json"))
        || !QFileInfo::exists(runtime)) {
        std::printf("SKIPPED  the real-model checks: the model files (%s) or the ONNX Runtime pack (%s) are not there\n", qPrintable(models), qPrintable(runtime));
    } else {
        const QString fontFile = qEnvironmentVariable("QB_HW_FONT", QStringLiteral("/usr/share/fonts/truetype/google-fonts/ofl/comicrelief/ComicRelief-Regular.ttf"));
        const int fid = QFileInfo::exists(fontFile) ? QFontDatabase::addApplicationFont(fontFile) : -1;
        realModel(models, fid >= 0 ? QFontDatabase::applicationFontFamilies(fid).value(0) : QStringLiteral("DejaVu Sans"));
    }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
