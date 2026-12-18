#pragma once
// 0.100.0 (item 138): the audio work of Read Aloud that is done on the finished PCM of a sentence, without any engine: finding the
// gaps the model leaves inside a sentence (at commas, colons and dashes) and making them longer or shorter by a factor, the
// silence that is put between the pieces (the pause after a sentence and after a paragraph), and the trimming of the model's own
// silence at both ends of a piece so that those pauses are the lengths the writer chose.
//
// Mono float PCM (-1..1) only. Nothing here reads a file or calls the engine, so the checks run it on synthetic audio.
// The rules are made so that speech is never cut: a gap is a run of frames (10 ms) whose loudness is far below the speech's own
// level, it must be long enough to be a pause and not the closing of a consonant, and a lengthened or shortened gap always keeps
// a part of its own sound at both ends.
#include <QList>
#include <QVector>

namespace qb {
namespace readaloud {
namespace audio {

struct Gap {
    qint64 start = 0;   // the first sample of the gap
    qint64 end = 0;     // one past the last sample
    qint64 length() const { return end - start; }
};

// The gaps inside the speech (not the silence before the first or after the last word) of at least `minMs`. Empty for audio
// that is (almost) silent altogether.
QList<Gap> findGaps(const QVector<float> &pcm, int rate, double minMs = 150.0);

// Every gap of at least `minMs` made `factor` times as long (0.25 .. 4.0; never shorter than `floorMs`, or than the gap itself
// when that is shorter); the speech between is not touched. `adjusted` (when given) gets the number of gaps changed.
QVector<float> scaleGaps(const QVector<float> &pcm, int rate, double factor, int *adjusted = nullptr, double minMs = 150.0,
                         double floorMs = 60.0);

// Silence of `ms` milliseconds.
QVector<float> silence(int rate, double ms);

// 0.100.0 (audit READALOUD-9): what a model returns is made safe before anything else looks at it: a sample that is not a number
// (NaN, infinity: a graphics card that overflowed) becomes 0 and the others are held to [-1, 1]. Returns how many were changed.
int sanitize(QVector<float> &pcm);

// 0.103.0 (item 204): the piece made louder or quieter by `db`; what would be louder than a sample can be is rounded off softly
// (above 0.85), never cut.
void gain(QVector<float> &pcm, double db);

// The silence at the beginning and at the end of a piece cut down to `leadMs` and `tailMs` (never more than there was; the speech
// and a margin the length of the kept silence stay). Returns the piece unchanged when it is silent altogether.
QVector<float> trimSilence(const QVector<float> &pcm, int rate, double leadMs = 20.0, double tailMs = 60.0);

// The loudness (RMS) that frames of speech reach in this piece (its 90th percentile): what the thresholds are relative to
double speechLevel(const QVector<float> &pcm, int rate);

// 0.108.0 (item 331): the integrated loudness of a piece after ITU-R BS.1770 (K-weighting, 400 ms blocks with 75 % overlap, the
// absolute gate at -70 LUFS and the relative gate 10 LU below), in LUFS; -100 when no block passes the absolute gate (a piece
// shorter than 400 ms, or silence).
double integratedLoudness(const QVector<float> &pcm, int rate);

// 0.108.0 (item 331): each sentence brought to `targetLufs` while it is read (some Qwen3-TTS voices read 2 to 3 dB louder from
// run to run, which no fixed gain of a voice holds), by at most `maxDb` either way; a piece that cannot be measured stays as it
// is. Returns the gain applied in dB.
double normalizeLoudness(QVector<float> &pcm, int rate, double targetLufs = -21.0, double maxDb = 6.0);

// 0.109.1 (item 408): the piece at `percent` % of its loudness (0 .. 200; 100 leaves it as it is). With `rampFromPercent` (0 .. 200)
// the first 10 ms go over from that loudness to the new one, so that a change in the middle of a sentence makes no click. Above
// 100 % the limiter below keeps the loud passages from distorting. Returns the limiter's largest gain reduction in dB (0: none).
double applyVolume(QVector<float> &pcm, int rate, int percent, int rampFromPercent = -1);

// 0.109.1 (item 408): a limiter for a whole piece: no sample louder than `ceiling` (-1 dBFS), and nothing is cut: the gain comes down
// smoothly over `attackMs` before a peak and goes back over `releaseMs` after it. Returns its largest gain reduction in dB.
double limit(QVector<float> &pcm, int rate, float ceiling = 0.891f, double attackMs = 5.0, double releaseMs = 80.0);

// 0.109.1 (item 408): where a sound output that was stopped and filled anew goes on: the sentence that plays at `playedMs` (of the
// sentences' ends `endMs`, cumulative, in milliseconds) and the sample in it at `rate`; sentence -1 when all of them have played
struct ResumePoint {
    int sentence = -1;
    qint64 sample = 0;
};
ResumePoint resumeAt(const QList<qint64> &endMs, qint64 playedMs, int rate);

} // namespace audio
} // namespace readaloud
} // namespace qb
