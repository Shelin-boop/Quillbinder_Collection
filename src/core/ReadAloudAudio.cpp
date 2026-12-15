#include "core/ReadAloudAudio.h"

#include <QtGlobal>
#include <algorithm>
#include <cmath>

namespace qb {
namespace readaloud {
namespace audio {

namespace {

int frameLength(int rate) { return qMax(1, rate / 100); }   // 10 ms

QVector<float> frameRms(const QVector<float> &pcm, int rate, int *frame)
{
    const int f = frameLength(rate);
    *frame = f;
    const int n = int(pcm.size() / f);
    QVector<float> rms(n);
    for (int i = 0; i < n; ++i) {
        double sum = 0;
        for (int j = 0; j < f; ++j) {
            const double v = pcm[i * f + j];
            sum += v * v;
        }
        rms[i] = float(std::sqrt(sum / f));
    }
    return rms;
}

float levelOf(const QVector<float> &rms)
{
    if (rms.isEmpty())
        return 0;
    QVector<float> s;   // only numbers: a NaN breaks the order that sorting needs
    s.reserve(rms.size());
    for (float v : rms)
        if (std::isfinite(v))
            s.append(v);
    if (s.isEmpty())
        return 0;
    std::sort(s.begin(), s.end());
    return s[int((s.size() - 1) * 0.9)];
}

// A frame is quiet when it is far below the speech's own level (about -30 dB); a piece whose speech level is itself tiny has no gaps
const float kQuiet = 0.03f;
const float kMinLevel = 0.01f;

} // namespace

namespace {
constexpr double kPi = 3.14159265358979323846, kSqrtHalf = 0.70710678118654752440;   // (MSVC has no M_PI without a define)
// one stage of the K-weighting: a biquad in direct form II transposed
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double run(double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};
// the K-weighting's two stages for a sample rate (the Audio EQ Cookbook's forms with the values the reference implementation
// pyloudnorm uses: a shelf of +4 dB above 1500 Hz, Q 1/sqrt(2); a high-pass at 38 Hz, Q 0.5)
Biquad shelfStage(double fs)
{
    const double A = std::pow(10.0, 4.0 / 40.0), w = 2 * kPi * 1500.0 / fs, al = std::sin(w) / (2 * kSqrtHalf), c = std::cos(w),
                 s = std::sqrt(A);
    const double a0 = (A + 1) - (A - 1) * c + 2 * s * al;
    Biquad q;
    q.b0 = A * ((A + 1) + (A - 1) * c + 2 * s * al) / a0;
    q.b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0;
    q.b2 = A * ((A + 1) + (A - 1) * c - 2 * s * al) / a0;
    q.a1 = 2 * ((A - 1) - (A + 1) * c) / a0;
    q.a2 = ((A + 1) - (A - 1) * c - 2 * s * al) / a0;
    return q;
}
Biquad highPassStage(double fs)
{
    const double w = 2 * kPi * 38.0 / fs, al = std::sin(w) / (2 * 0.5), c = std::cos(w), a0 = 1 + al;
    Biquad q;
    q.b0 = (1 + c) / 2 / a0;
    q.b1 = -(1 + c) / a0;
    q.b2 = (1 + c) / 2 / a0;
    q.a1 = -2 * c / a0;
    q.a2 = (1 - al) / a0;
    return q;
}
} // namespace

double loudness(const QVector<float> &pcm, int rate)
{
    if (pcm.isEmpty() || rate <= 0)
        return -100;
    const double fs = rate;
    Biquad sh = shelfStage(fs), hp = highPassStage(fs);
    QVector<double> y(pcm.size());
    for (int i = 0; i < pcm.size(); ++i)
        y[i] = hp.run(sh.run(std::isfinite(pcm[i]) ? pcm[i] : 0.0f));
    const int block = qMin(int(0.4 * fs), int(y.size())), step = qMax(1, qMin(int(0.1 * fs), block));
    QVector<double> z;
    for (int start = 0; start + block <= y.size(); start += step) {
        double sum = 0;
        for (int i = start; i < start + block; ++i)
            sum += y[i] * y[i];
        z << sum / block;
    }
    auto loud = [](double ms) { return -0.691 + 10 * std::log10(std::max(ms, 1e-12)); };
    QVector<double> above;
    for (double v : z)
        if (loud(v) > -70)
            above << v;
    if (above.isEmpty())
        return -100;
    double mean = 0;
    for (double v : above)
        mean += v;
    mean /= above.size();
    const double rel = loud(mean) - 10;
    double sum = 0;
    int n = 0;
    for (double v : above)
        if (loud(v) > rel) {
            sum += v;
            ++n;
        }
    return n ? loud(sum / n) : -100;
}

double level(QVector<float> &pcm, int rate, double gainDb, double maxDb)
{
    gain(pcm, gainDb);
    const double now = loudness(pcm, rate);
    if (now <= -70)
        return 0;   // (no speech: a gain would only lift the noise)
    const double fix = qBound(-maxDb, kTargetLufs - now, maxDb);
    gain(pcm, fix);
    return std::fabs(fix) < 0.05 ? 0 : fix;
}

void gain(QVector<float> &pcm, double db)
{
    if (std::fabs(db) < 0.05)
        return;
    const float factor = float(std::pow(10.0, db / 20.0)), knee = 0.85f, room = 1.0f - knee;
    for (float &v : pcm) {
        v *= factor;
        const float a = std::fabs(v);
        if (a > knee)
            v = std::copysign(knee + room * std::tanh((a - knee) / room), v);
    }
}

int sanitize(QVector<float> &pcm)
{
    int changed = 0;
    for (float &v : pcm) {
        if (!std::isfinite(v)) {
            v = 0.0f;
            ++changed;
        } else if (v > 1.0f || v < -1.0f) {
            v = v > 0 ? 1.0f : -1.0f;
            ++changed;
        }
    }
    return changed;
}

double speechLevel(const QVector<float> &pcm, int rate)
{
    int f = 0;
    return double(levelOf(frameRms(pcm, rate, &f)));
}

QList<Gap> findGaps(const QVector<float> &pcm, int rate, double minMs)
{
    QList<Gap> out;
    if (rate <= 0 || pcm.isEmpty())
        return out;
    int f = 0;
    const QVector<float> rms = frameRms(pcm, rate, &f);
    const float level = levelOf(rms);
    if (level < kMinLevel)
        return out;
    const float limit = level * kQuiet;
    int first = -1, last = -1;
    for (int i = 0; i < rms.size(); ++i)
        if (rms[i] >= limit) {
            if (first < 0)
                first = i;
            last = i;
        }
    if (first < 0)
        return out;
    const int minFrames = int(std::ceil(minMs / 10.0));
    int i = first;
    while (i <= last) {
        if (rms[i] >= limit) {
            ++i;
            continue;
        }
        int j = i;
        while (j <= last && rms[j] < limit)
            ++j;
        if (j - i >= minFrames)
            out.append({qint64(i) * f, qint64(j) * f});
        i = j;
    }
    return out;
}

QVector<float> scaleGaps(const QVector<float> &pcm, int rate, double factor, int *adjusted, double minMs, double floorMs)
{
    if (adjusted)
        *adjusted = 0;
    if (rate <= 0 || !(factor > 0) || qFuzzyCompare(factor, 1.0))
        return pcm;
    factor = qBound(0.25, factor, 4.0);
    const QList<Gap> gaps = findGaps(pcm, rate, minMs);
    if (gaps.isEmpty())
        return pcm;
    const qint64 floorSamples = qint64(std::llround(floorMs * rate / 1000.0));
    QVector<float> out;
    out.reserve(int(pcm.size() * qMax(1.0, factor)));
    qint64 pos = 0;
    for (const Gap &g : gaps) {
        for (qint64 k = pos; k < g.start; ++k)
            out.append(pcm[int(k)]);
        const qint64 len = g.length();
        qint64 want = qint64(std::llround(double(len) * factor));
        if (factor < 1.0)
            want = qMax(want, qMin(len, floorSamples));   // never shorter than the floor (or than the gap was)
        want = qMax<qint64>(want, 1);
        if (want == len) {
            for (qint64 k = g.start; k < g.end; ++k)
                out.append(pcm[int(k)]);
        } else if (want < len) {
            // shorter: the beginning and the end of the gap stay (the sound dies away and comes back as it did)
            const qint64 head = want / 2, tail = want - head;
            for (qint64 k = 0; k < head; ++k)
                out.append(pcm[int(g.start + k)]);
            for (qint64 k = len - tail; k < len; ++k)
                out.append(pcm[int(g.start + k)]);
        } else {
            // longer: the gap's own quiet middle is repeated
            const qint64 head = len / 4, tail = len / 4;
            for (qint64 k = 0; k < head; ++k)
                out.append(pcm[int(g.start + k)]);
            const qint64 midStart = len / 4, midLen = qMax<qint64>(1, len - head - tail);
            const qint64 extra = want - head - tail;
            for (qint64 k = 0; k < extra; ++k)
                out.append(pcm[int(g.start + midStart + (k % midLen))]);
            for (qint64 k = len - tail; k < len; ++k)
                out.append(pcm[int(g.start + k)]);
        }
        if (adjusted)
            ++*adjusted;
        pos = g.end;
    }
    for (qint64 k = pos; k < pcm.size(); ++k)
        out.append(pcm[int(k)]);
    return out;
}

QVector<float> silence(int rate, double ms)
{
    QVector<float> s;
    if (rate > 0 && ms > 0)
        s.fill(0.0f, int(std::llround(ms * rate / 1000.0)));
    return s;
}

QVector<float> trimSilence(const QVector<float> &pcm, int rate, double leadMs, double tailMs)
{
    if (rate <= 0 || pcm.isEmpty())
        return pcm;
    int f = 0;
    const QVector<float> rms = frameRms(pcm, rate, &f);
    const float level = levelOf(rms);
    if (level < kMinLevel)
        return pcm;
    const float limit = level * kQuiet * 0.5f;   // half as strict as a gap: soft endings of words stay
    int first = -1, last = -1;
    for (int i = 0; i < rms.size(); ++i)
        if (rms[i] >= limit) {
            if (first < 0)
                first = i;
            last = i;
        }
    if (first < 0)
        return pcm;
    const qint64 lead = qint64(std::llround(leadMs * rate / 1000.0)), tail = qint64(std::llround(tailMs * rate / 1000.0));
    const qint64 speechStart = qint64(first) * f;
    const qint64 speechEnd = qMin<qint64>(pcm.size(), qint64(last + 1) * f);
    const qint64 from = qMax<qint64>(0, speechStart - lead);
    const qint64 to = qMin<qint64>(pcm.size(), speechEnd + tail);
    if (from == 0 && to == pcm.size())
        return pcm;
    return pcm.mid(int(from), int(to - from));
}

} // namespace audio
} // namespace readaloud
} // namespace qb
