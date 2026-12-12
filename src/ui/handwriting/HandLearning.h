#pragma once
// 0.105.0 (item 251): Handwriting learns every writer's hand, in two steps, on this device only (the corrected lines of LearningStore;
// the learning switch and "Delete" of File > Options > Handwriting cover these files too).
//
// Step 1, from the first correction: the writer's own words and letter mix-ups. A word the writer corrects ("cot" to "cat") is aligned
// letter by letter; each pair that differs ("o" read where "a" was written) is counted, and so is every word of the corrected line.
// The readings of a new word (the recognizer's first choice and its alternatives, and a few made by the writer's known mix-ups that
// give one of the writer's words) are ranked again: the recognizer's order, the writer's words and the writer's mix-ups. The first
// choice changes only when the writer's own data speak clearly for another reading.
//
// Step 2, from about 150 corrected lines: the recognizer's last layer (PP-OCRv6 small: a MatMul of the 120 features of each step with
// [120, 1623], plus a bias) is trained again on the device, in the program's own code (no training library): only the rows of the
// characters the writer's lines use (and the blank), with the CTC loss (forward-backward), Adam, and a pull back to the model's own
// weights. Every tenth line is kept back; the new rows are used only if they read those lines with fewer errors than the model's own.
// It runs in the background, never on battery or in the energy-saving mode, and again after every 50 new lines.
//
// The model's file is read as it is (ONNX: protocol buffers, read by the few rules this needs) to find that layer and its weights, and
// the copy the program runs gets the layer's input as a second output (the features). The trained rows are kept with the model's
// SHA-256: a model that changed makes them unused.
#include "ui/handwriting/Recognizer.h"
#include "ui/handwriting/WordLayer.h"

#include <QByteArray>
#include <QHash>
#include <QPair>
#include <QString>
#include <QVector>
#include <functional>

namespace qb {
namespace handwriting {

// ---------------------------------------------------------------- step 1
class WriterHand
{
public:
    static WriterHand &instance(); // the device's, read from file() at the first use
    static QString file();         // <data folder>/handwriting-hand.json

    // a word read as `read` was corrected to `corrected`, in the line `line` as it is now (the line's words are the writer's words)
    void learn(const QString &read, const QString &corrected, const QString &line);
    // the readings of the words ranked anew (Result::words in the same order)
    Result rank(const Result &r) const;
    Word rank(const Word &w) const;
    int wordCount(const QString &word) const;                             // how often the writer used the word (lower case)
    int mixCount(const QString &readPiece, const QString &rightPiece) const; // how often the one was read where the other was written
    bool isEmpty() const { return m_words.isEmpty() && m_mix.isEmpty(); }
    void clear(); // forgets everything and removes the file
    // the pairs of letters that differ when `read` is aligned with `corrected` ("" stands for a letter that is missing on one side)
    static QList<QPair<QString, QString>> mixups(const QString &read, const QString &corrected);
    bool load(const QString &path);
    bool save(const QString &path) const;

private:
    QHash<QString, int> m_words;
    QHash<QString, int> m_mix; // "<read>\t<right>"
    bool m_loaded = false;
};

// ---------------------------------------------------------------- step 2
struct Head {
    QString features;         // the name of the layer's input (steps x dim)
    QString logits;           // the model's first output
    int dim = 0, classes = 0;
    QVector<float> weight;    // dim x classes, as in the model
    QVector<float> bias;      // classes
    bool valid() const { return dim > 0 && classes > 0 && weight.size() == qsizetype(dim) * classes && bias.size() == classes; }
};
// Finds the classifier at the end of an ONNX model (a MatMul whose second input is a float initializer [dim, classes], then an Add with
// a float initializer [classes]), reads its weights, and makes `withFeatures`: the model with the MatMul's first input added as a second
// graph output. False with the reason when the model is not like that.
bool readHead(const QByteArray &model, int classes, Head *head, QByteArray *withFeatures, QString *why = nullptr);

struct PersonalLayer {
    QByteArray modelSha;      // SHA-256 of the model file the rows were trained for
    int dim = 0, classes = 0;
    QVector<int> rows;        // the classes replaced
    QVector<float> weight;    // rows x dim
    QVector<float> bias;      // rows
    int lines = 0;            // corrected lines it was trained on
    double errorsBefore = 0, errorsAfter = 0; // the held-back lines' errors per character, with the model's rows and with these
    qint64 trainedAt = 0;     // ms since the epoch
    bool valid() const
    {
        return dim > 0 && classes > 0 && !rows.isEmpty() && weight.size() == qsizetype(rows.size()) * dim && bias.size() == rows.size();
    }
    // the logits (classes x steps, as the model gives them) with these rows computed from the features (steps x dim)
    void apply(const float *features, int steps, float *logits) const;
    QByteArray toBytes() const;
    static bool fromBytes(const QByteArray &bytes, PersonalLayer *out);
    static QString file(); // <data folder>/handwriting-layer.bin
};

constexpr int kTrainFrom = 150;      // corrected lines before the first training
constexpr int kTrainAgainAfter = 50; // new lines before the next one

struct TrainingLine {
    QVector<float> features; // steps x dim
    QVector<float> logits;   // classes x steps (the model's own)
    int steps = 0;
    QVector<int> labels;     // the corrected text by the codec
};
struct TrainReport {
    bool used = false;       // the new rows read the held-back lines better
    int trainLines = 0, heldLines = 0;
    double errorsBefore = 0, errorsAfter = 0;
    QString why;             // when nothing was trained
};
// Trains the rows of the classes the lines' labels use (and the blank) on nine lines of ten and compares on the tenth. `out` gets the
// rows in any case (report.used says whether they are to be used). `stop` (may be empty) ends it early (false: nothing used).
TrainReport train(const Head &head, const QList<TrainingLine> &lines, int blank, PersonalLayer *out, const std::function<bool()> &stop = {});
// the labels of a text by the codec (decomposed, so that a combining mark is a label of its own; a character the codec does not know is
// left out)
QVector<int> labelsOf(const QString &text, const Codec &codec);
// the greedy reading's errors (edit distance of the labels) of one line, with the logits as given
int greedyErrors(const QVector<float> &logits, int classes, int steps, int blank, const QVector<int> &labels);

} // namespace handwriting
} // namespace qb
