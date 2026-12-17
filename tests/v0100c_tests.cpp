// Read Aloud's engine and core (0.100.0, items 136 and 138), without a window: the one model, the synthesis settings (liveliness,
// a fixed seed, pitch), the pauses (after a sentence, after a paragraph, inside a sentence), the gaps on synthetic audio, the style
// clips and the 0.99.0 voice clips as the fallback, the pronunciation list (whole words, case, every language; kept in a backup, in an
// encrypted project, through a reload and through Live Sync), the switch of a 0.99.0 setting from Pocket TTS, the list of the files of
// removed models, the model state for the Play button, the read-ahead's "waiting" and the catalog without Pocket TTS; the volume
// changed while a reading plays or is paused (0.109.1, item 408).
// A fake libqbai (tests/fakeqbai) makes the speech; one check with the real model is skipped with a clear line when its files are not
// there (QB_V0100C_REAL_DIR: a folder with talker.gguf and tokenizer-12hz-Q8_0.gguf; QB_V0100C_REAL_CLIP: a reference clip as .wav and
// QB_V0100C_REAL_CLIP_TEXT what it says; the engine is <build>/qbai/libqbai.so.1).
//
//   xvfb-run -a ./qb_v0100c_tests /tmp/shots
#include "engine_names.h"
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/Backup.h"
#include "core/BinderModel.h"
#include "core/ModelMemory.h"
#include "core/Project.h"
#include "core/Pronunciation.h"
#include "core/ReadAloud.h"
#include "core/ReadAloudAudio.h"
#include "core/Zip.h"
#include "core/collab/IndexDiff.h"
#include "core/collab/OpApply.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/Vault.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibrary>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <cmath>
#include <cstdio>

using namespace qb;
using namespace qb::readaloud;
namespace au = qb::readaloud::audio;

static int failures = 0;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}
static void info(const QString &s)
{
    std::printf("%s\n", qPrintable(s));
    std::fflush(stdout);
}
static bool waitFor(const std::function<bool()> &cond, int ms = 10000)
{
    QElapsedTimer t;
    t.start();
    while (!cond() && t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(5);
    }
    return cond();
}
static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(data);
}
static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static QByteArray wavFile(int rate, int samples, int amplitude = 3000)
{
    QByteArray d;
    auto le = [&](quint32 v, int n) { for (int i = 0; i < n; ++i) d.append(char((v >> (8 * i)) & 0xff)); };
    d += "RIFF"; le(36 + samples * 2, 4); d += "WAVEfmt "; le(16, 4); le(1, 2); le(1, 2); le(rate, 4); le(rate * 2, 4); le(2, 2); le(16, 2);
    d += "data"; le(samples * 2, 4);
    for (int i = 0; i < samples; ++i) le(quint16(qint16(amplitude * ((i / 20) % 2 ? 1 : -1))), 2);
    return d;
}

// ---- the fake engine's own functions
typedef void (*OutStats)(int *, long long *, int *, int *, int *, int *);
typedef void (*OutScale)(double);
typedef void (*OutLevel)(double *, double *);
typedef void (*LastSynth)(int *, double *, long long *, int *);
typedef long long (*LastVoice)(char *, int, char *, int);
typedef double (*LastPitch)();
static OutStats g_outStats = nullptr;
static OutScale g_outScale = nullptr;
static OutLevel g_outLevel = nullptr;
static LastSynth g_lastSynth = nullptr;
static LastVoice g_lastVoice = nullptr;
static LastPitch g_lastPitch = nullptr;
static long long outWritten() { long long v = 0; g_outStats(nullptr, &v, nullptr, nullptr, nullptr, nullptr); return v; }

// ======================================================================================================== synthetic audio

static const int kRate = 24000;
static QVector<float> tone(double ms, double amp = 0.3, double freq = 330.0)
{
    QVector<float> v(int(ms * kRate / 1000.0));
    for (int i = 0; i < v.size(); ++i)
        v[i] = float(amp * std::sin(2.0 * M_PI * freq * i / kRate));
    return v;
}
static QVector<float> quiet(double ms, double noise = 0.0)
{
    QVector<float> v(int(ms * kRate / 1000.0), 0.0f);
    for (int i = 0; i < v.size() && noise > 0; ++i)
        v[i] = float(noise * std::sin(i * 0.7));
    return v;
}
static QVector<float> join(std::initializer_list<QVector<float>> parts)
{
    QVector<float> out;
    for (const QVector<float> &p : parts)
        out += p;
    return out;
}
// the samples that are speech (loud): their number and their sum of squares
static void speechOf(const QVector<float> &v, qint64 *count, double *energy)
{
    qint64 n = 0;
    double e = 0;
    for (float x : v)
        if (std::fabs(x) > 0.05f) {
            ++n;
            e += double(x) * x;
        }
    *count = n;
    *energy = e;
}

static void audioTests()
{
    std::printf("== the gaps and the silence, on synthetic audio\n");
    // 200 ms of silence, speech 400 ms, a gap of 300 ms, speech 400 ms, a short pause of 80 ms, speech 300 ms, 300 ms of silence
    const QVector<float> a = join({quiet(200), tone(400), quiet(300), tone(400, 0.25, 440), quiet(80), tone(300, 0.3, 220), quiet(300)});
    const QList<au::Gap> gaps = au::findGaps(a, kRate);
    check(gaps.size() == 1, QStringLiteral("one gap is found: the pause of 300 ms (not the silence at the ends, not the closing of 80 ms)"),
          QString::number(gaps.size()));
    if (gaps.size() == 1) {
        const double startMs = gaps[0].start * 1000.0 / kRate, lenMs = gaps[0].length() * 1000.0 / kRate;
        check(std::fabs(startMs - 600) <= 10 && std::fabs(lenMs - 300) <= 20, QStringLiteral("... where it is, as long as it is (%1 ms at %2 ms)").arg(lenMs).arg(startMs));
    }
    check(au::findGaps(quiet(2000), kRate).isEmpty() && au::findGaps(QVector<float>(), kRate).isEmpty() && au::findGaps(tone(1000), kRate).isEmpty(),
          QStringLiteral("silence, nothing, and speech without a pause have no gaps"));
    // a gap that is not digital silence but a low noise
    check(au::findGaps(join({tone(400), quiet(250, 0.003), tone(400)}), kRate).size() == 1, QStringLiteral("a gap of quiet noise is a gap too"));
    check(au::findGaps(join({tone(400, 0.005), quiet(250, 0.0001), tone(400, 0.005)}), kRate).isEmpty(), QStringLiteral("a piece whose speech is itself almost inaudible has no gaps (nothing is changed in it)"));

    qint64 n0 = 0, n1 = 0;
    double e0 = 0, e1 = 0;
    speechOf(a, &n0, &e0);
    for (double factor : {2.0, 1.5, 0.5, 0.25, 4.0}) {
        int changed = 0;
        const QVector<float> b = au::scaleGaps(a, kRate, factor, &changed);
        speechOf(b, &n1, &e1);
        const double wantGap = qMax(300.0 * factor, 60.0);
        const double gotGap = (b.size() - a.size()) * 1000.0 / kRate + 300.0;
        check(changed == 1 && std::fabs(gotGap - wantGap) <= 25 && n1 == n0 && std::fabs(e1 - e0) < 1e-6 * e0,
              QStringLiteral("gaps x%1: the gap is %2 ms (wanted %3), the speech is untouched (%4 samples of it, the same energy)")
                  .arg(factor).arg(gotGap, 0, 'f', 0).arg(wantGap, 0, 'f', 0).arg(n1));
    }
    {
        // never shorter than the floor: 0.1 is taken as 0.25 (75 ms), and a floor of 60 ms holds
        const QVector<float> b = au::scaleGaps(a, kRate, 0.1);
        const double gotGap = (b.size() - a.size()) * 1000.0 / kRate + 300.0;
        check(gotGap >= 60.0 && std::fabs(gotGap - 75.0) <= 25, QStringLiteral("a factor below 0.25 is taken as 0.25; the gap stays above the floor (%1 ms)").arg(gotGap, 0, 'f', 0));
        int changed = -1;
        const QVector<float> same = au::scaleGaps(a, kRate, 1.0, &changed);
        check(same == a && changed == 0, QStringLiteral("factor 1: the audio is returned as it is"));
        const QVector<float> noGaps = au::scaleGaps(tone(800), kRate, 3.0, &changed);
        check(noGaps == tone(800) && changed == 0, QStringLiteral("audio without a gap is not changed by any factor"));
    }
    {
        // the shortened and the lengthened audio, speech sample by sample: the speech before the gap and after it is the same
        const QVector<float> longer = au::scaleGaps(a, kRate, 2.0);
        const int firstEnd = int(0.6 * kRate), afterOrig = int(0.9 * kRate);
        bool before = true, after = true;
        for (int i = 0; i < firstEnd; ++i)
            before = before && longer[i] == a[i];
        const int shift = int(longer.size() - a.size());
        for (int i = afterOrig; i < a.size(); ++i)
            after = after && longer[i + shift] == a[i];
        check(before && after, QStringLiteral("before the gap and after it every sample is the original one (shifted by the added gap)"));
    }
    // a real-looking mix of gaps: random pieces; no factor changes the speech
    {
        quint32 seed = 12345;
        auto rnd = [&seed](int n) { seed = seed * 1664525u + 1013904223u; return int((seed >> 8) % quint32(n)); };
        bool allSame = true;
        for (int round = 0; round < 20; ++round) {
            QVector<float> v = quiet(100 + rnd(300));
            for (int k = 0; k < 6; ++k) {
                v += tone(150 + rnd(500), 0.1 + 0.002 * rnd(200), 150.0 + rnd(400));
                v += quiet(rnd(2) ? 40 + rnd(80) : 160 + rnd(500), rnd(2) ? 0.0 : 0.002);
            }
            v += tone(300);
            v += quiet(250);
            speechOf(v, &n0, &e0);
            for (double f : {0.3, 0.7, 1.8, 3.5}) {
                speechOf(au::scaleGaps(v, kRate, f), &n1, &e1);
                allSame = allSame && n1 == n0 && std::fabs(e1 - e0) <= 1e-6 * e0;
            }
        }
        check(allSame, QStringLiteral("random speech with random pauses, four factors each: the speech is never cut (same samples, same energy)"));
    }
    // the silence at the ends
    {
        const QVector<float> t = au::trimSilence(a, kRate);
        qint64 nt = 0;
        double et = 0;
        speechOf(t, &nt, &et);
        speechOf(a, &n0, &e0);
        const double expectMs = 400 + 300 + 400 + 80 + 300 + 20 + 60;
        check(std::fabs(t.size() * 1000.0 / kRate - expectMs) <= 25 && nt == n0, QStringLiteral("the model's silence at both ends is cut to 20 ms before and 60 ms after (%1 ms)").arg(t.size() * 1000.0 / kRate, 0, 'f', 0));
        check(au::trimSilence(quiet(500), kRate) == quiet(500) && au::trimSilence(QVector<float>(), kRate).isEmpty(), QStringLiteral("a silent piece is left alone"));
        check(au::trimSilence(tone(500), kRate) == tone(500), QStringLiteral("a piece without silence at the ends is left alone"));
        // a soft ending stays: a fading tail of a word
        QVector<float> fade = tone(500);
        for (int i = 0; i < 2400; ++i)
            fade[fade.size() - 2400 + i] *= float(1.0 - i / 2400.0);
        const QVector<float> tf = au::trimSilence(join({fade, quiet(400)}), kRate);
        check(tf.size() >= fade.size() && tf.size() <= fade.size() + int(0.07 * kRate), QStringLiteral("a fading word ending is not cut"), QString::number(tf.size() - fade.size()));
        check(au::silence(kRate, 250).size() == 6000 && au::silence(kRate, 0).isEmpty() && au::silence(0, 100).isEmpty(), QStringLiteral("silence(250 ms) is 6000 samples"));
    }
}

// ======================================================================================================== the pronunciation list

static void pronunciationTests()
{
    std::printf("== the pronunciation list\n");
    using pronunciation::Entry;
    using pronunciation::List;
    const List list{{QStringLiteral("Hermione"), QStringLiteral("Her my oh nee")}, {QStringLiteral("Ann"), QStringLiteral("Anne")},
                    {QStringLiteral("New York"), QStringLiteral("Noo York")}, {QStringLiteral("New"), QStringLiteral("Nyoo")},
                    {QStringLiteral("Müller"), QStringLiteral("Mueller")}, {QStringLiteral("Москва"), QStringLiteral("Maskva")}};
    auto ap = [&](const QString &t) { return pronunciation::apply(t, list); };
    check(ap(QStringLiteral("Hermione came.")) == QLatin1String("Her my oh nee came."), QStringLiteral("a word is respelled"));
    check(ap(QStringLiteral("HERMIONE and hermione and Hermione's")) == QLatin1String("Her my oh nee and Her my oh nee and Her my oh nee's"),
          QStringLiteral("upper, lower and mixed case alike (an apostrophe ends the word)"));
    check(ap(QStringLiteral("Anna and Ann.")) == QLatin1String("Anna and Anne."), QStringLiteral("whole words only: \"Ann\" does not change \"Anna\""));
    check(ap(QStringLiteral("Joann, Ann-Marie, (Ann)")) == QLatin1String("Joann, Anne-Marie, (Anne)"), QStringLiteral("inside another word no, beside punctuation yes"));
    check(ap(QStringLiteral("New York and Newton and New Jersey")) == QLatin1String("Noo York and Newton and Nyoo Jersey"),
          QStringLiteral("the longest entry first (\"New York\" before \"New\"), \"Newton\" untouched"));
    check(ap(QStringLiteral("Herr Müller aus MÜLLER-Werke; Москва, москва")) == QString::fromUtf8("Herr Mueller aus Mueller-Werke; Maskva, Maskva"),
          QStringLiteral("every language: German, Cyrillic: one list for all of them"));
    check(ap(QStringLiteral("Nothing to change here.")) == QLatin1String("Nothing to change here.") && pronunciation::apply(QString(), list).isEmpty()
              && pronunciation::apply(QStringLiteral("Hermione"), {}) == QLatin1String("Hermione"),
          QStringLiteral("no entry, no text, no list: unchanged"));
    check(pronunciation::apply(QStringLiteral("Ann"), {{QStringLiteral("Ann"), QStringLiteral("Ann Ann")}}) == QLatin1String("Ann Ann"),
          QStringLiteral("a respelling is never replaced again"));
    const List norm = pronunciation::normalized({{QStringLiteral(" Zed "), QStringLiteral("zee")}, {QStringLiteral("alpha"), QStringLiteral("al fa")},
                                                  {QStringLiteral("Alpha"), QStringLiteral("ahl fah")}, {QString(), QStringLiteral("x")},
                                                  {QStringLiteral("empty"), QString()}});
    check(norm.size() == 2 && norm[0].word == QLatin1String("Alpha") && norm[0].spoken == QLatin1String("ahl fah") && norm[1].word == QLatin1String("Zed"),
          QStringLiteral("normalized: trimmed, empty entries dropped, a word twice (any case) once (the last), sorted"), QString::number(norm.size()));
    check(pronunciation::occurrences(QStringLiteral("Ann met ann, not Anna."), {QStringLiteral("Ann"), QStringLiteral("x")}) == 2, QStringLiteral("occurrences counts whole words"));
}

// ======================================================================================================== projects

static const QByteArray kWriterPass = "correct horse battery staple again";
static const QByteArray kRecoveryPass = "the recovery words are kept on paper";

static void projectTests(const QString &W)
{
    std::printf("== the list belongs to the project: reload, backup, encrypted project, Live Sync\n");
    using pronunciation::Entry;
    QString err;
    auto p = Project::create(W, QStringLiteral("Lamp"), &err);
    check(p != nullptr, QStringLiteral("(a project is made)"), err);
    if (!p)
        return;
    const QByteArray plainIndex = p->indexBytes();
    check(!plainIndex.contains("Pronunciation") && !plainIndex.contains("needs="), QStringLiteral("a project without entries has no section and needs no newer version"));
    p->setPronunciations({{QStringLiteral("Hermione"), QStringLiteral("Her my oh nee")}, {QStringLiteral("Müller"), QStringLiteral("Mueller")},
                          {QString(), QStringLiteral("dropped")}});
    check(p->pronunciations.size() == 2 && p->pronunciations[0].word == QLatin1String("Hermione"), QStringLiteral("setPronunciations keeps the normalized list"));
    const QByteArray idx = p->indexBytes();
    check(idx.contains("<Pronunciations>") && idx.contains("needs=\"0.100.0\""), QStringLiteral("the list is a section of the project file, and the project needs 0.100.0 (an older program would drop it)"));
    const QString indexPath = p->indexPath(), folder = p->folderPath();
    check(p->save(&err), QStringLiteral("(saved)"), err);
    const pronunciation::List expected = p->pronunciations;
    p.reset();
    {
        auto q = Project::open(indexPath, &err);
        check(q && q->pronunciations == expected, QStringLiteral("a reload of the project: the list is there, entry by entry"), err);
        if (q) {
            // a backup carries it
            const QString bdir = W + QStringLiteral("/backups");
            QString made, why;
            const bool ok = backup::backupProject(q.get(), bdir, 3, &made, &why);
            check(ok && !made.isEmpty(), QStringLiteral("(a backup is made)"), why);
            QString restoredFile;
            const QString restored = ok ? backup::restore(made, W + QStringLiteral("/restored"), &restoredFile, &why) : QString();
            auto r = restored.isEmpty() ? nullptr : Project::open(restoredFile, &why);
            check(r && r->pronunciations == expected, QStringLiteral("a backup, restored and opened: the list is there"), why);
            // Live Sync: another copy of the project, without the list, is brought to the same by the section operation
            auto other = Project::create(W, QStringLiteral("Lamp elsewhere"), &err);
            if (other) {
                QString derr;
                // (the two projects are made apart, so their binders differ: only the list's own operations are taken)
                auto only = [](const collab::OpList &all) {
                    collab::OpList r;
                    for (const collab::Op &o : all)
                        if (o.kind == collab::Op::Section && o.name == QLatin1String("Pronunciations"))
                            r << o;
                    return r;
                };
                const collab::OpList ops = only(collab::diffIndex(other->indexBytes(), q->indexBytes(), &derr));
                bool section = !ops.isEmpty();
                check(section, QStringLiteral("Live Sync: the list is a section operation of the project file"), derr);
                QString aerr;
                check(collab::applyToProject(other.get(), ops, &aerr) && other->pronunciations == expected,
                      QStringLiteral("... and applied on the other device the list is the same"), aerr);
                // removing the entries travels too
                q->setPronunciations({});
                const collab::OpList ops2 = only(collab::diffIndex(other->indexBytes(), q->indexBytes(), &derr));
                check(collab::applyToProject(other.get(), ops2, &aerr) && other->pronunciations.isEmpty(), QStringLiteral("... an emptied list too"), aerr);
            }
        }
    }
    // an encrypted project
    if (!crypto::available()) {
        info(QStringLiteral("(no encryption in this build: the encrypted-project check is skipped)"));
        return;
    }
    crypto::KeyRing &ring = crypto::KeyRing::device();
    const QString writer = ring.createKey(QStringLiteral("Test Writer"), kWriterPass);
    const QString recovery = ring.createKey(QStringLiteral("Test Recovery"), kRecoveryPass);
    ring.removeKey(recovery, true);
    ring.unlock(writer, kWriterPass);
    ring.save(crypto::KeyRing::deviceDir());
    crypto::keyfolder::setRoles(crypto::keyfolder::Roles{writer, recovery});
    const crypto::Recipients rec{writer, recovery};
    auto e = Project::open(indexPath, &err);
    if (!e)
        return;
    e->setPronunciations(expected);
    e->save(&err);
    e.reset();
    check(crypto::encryptFolder(folder, rec, {}, &err), QStringLiteral("(the project is encrypted)"), err);
    bool leak = false;
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext())
        leak = leak || readAll(it.next()).contains("Hermione");
    check(!leak, QStringLiteral("an encrypted project: no file of the folder holds the words of the list"));
    auto enc = Project::open(indexPath, &err);
    check(enc && enc->isEncrypted() && enc->pronunciations == expected, QStringLiteral("... and it opens with the list in it"), err);
}

// ======================================================================================================== the catalog and the settings

static void catalogTests(const QString &sourceDir)
{
    std::printf("== the catalog without Pocket TTS, the one model\n");
    const QByteArray json = readAll(sourceDir + QStringLiteral("/resources/ai/models.json"));
    QString err;
    const ai::Catalog cat = ai::Catalog::fromJson(json, &err);
    check(!cat.models.isEmpty(), QStringLiteral("(the program's catalog is read)"), err);
    QStringList qwen;
    for (const ai::CatalogModel &m : cat.models)
        if (m.engine == QLatin1String("qwen3-tts"))
            qwen << m.id;
    // (0.102.0: the small voices are checked in tests/v0100i_tests.cpp)
    check(qwen == QStringList({QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("qwen3-tts-0.6b-q8")}), QStringLiteral("the catalog has Qwen3-TTS in two sizes: 1.7B and 0.6B, 8-bit"), qwen.join(QLatin1Char(' ')));
    check(modelOrder() == QStringList({QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("qwen3-tts-0.6b-q8"), QStringLiteral("pocket-"), QStringLiteral("phonon-")}) && modelId() == QLatin1String("qwen3-tts-1.7b-q8"),
          QStringLiteral("the table of the models: the biggest first"));
    const ai::CatalogModel *m = cat.model(modelId());
    check(m && m->engineKind() == QBAI_TTS_QWEN && m->memoryMB == 5800 && m->sizeMB == 2261, QStringLiteral("... the 2,261 MB model that needs about 5,800 MB"));
    // 0.108.0 (the user, 2026-12-17): English and German only
    QStringList other;
    for (const QString &l : {QStringLiteral("es"), QStringLiteral("fr"), QStringLiteral("pt"), QStringLiteral("it"), QStringLiteral("ru"),
                             QStringLiteral("id"), QStringLiteral("tr"), QStringLiteral("pl"), QStringLiteral("nl")})
        if (languageHasModel(l))
            other << l;
    check(other.isEmpty() && languageHasModel(QStringLiteral("en")) && languageHasModel(QStringLiteral("de"))
              && m && m->languages == QStringList({QStringLiteral("en"), QStringLiteral("de")}),
          QStringLiteral("Read Aloud speaks English and German, no other language"), other.join(QLatin1Char(' ')));
    {
        Settings fr;
        fr.language = QStringLiteral("fr");
        check(effectiveLanguage(fr) == QLatin1String("en") || effectiveLanguage(fr) == QLatin1String("de"),
              QStringLiteral("a stored French reading language of an earlier version reads English or German"), effectiveLanguage(fr));
    }
    {
        QStringList ids;
        for (const ai::CatalogModel *x : modelsFor(QStringLiteral("de"), cat))
            ids << x->id;
        check(ids == QStringList({QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("qwen3-tts-0.6b-q8"), QStringLiteral("pocket-de")}), QStringLiteral("modelsFor(German): the two sizes of Qwen3-TTS and Pocket TTS"), ids.join(QLatin1Char(' ')));
    }
    check(isRetiredModel(QStringLiteral("pocket-tts-en")) && isRetiredModel(QStringLiteral("qwen3-tts-1.7b-q4")) && !isRetiredModel(modelId()) && !isRetiredModel(QStringLiteral("qwen3-tts-0.6b-q8")),
          QStringLiteral("the retired ids: the old Pocket TTS and the 1.7B Q4"));

    // the interface of the engine: libqbai holds no Pocket TTS any more
    const QByteArray header = readAll(sourceDir + QStringLiteral("/src/tools/QbAi.h")), engine = readAll(sourceDir + QStringLiteral("/engines/qbai/qbai.cpp"));
    check(header.contains("#define QBAI_API_VERSION 3") && header.contains("QBAI_TTS_POCKET = 5") && header.contains("float temperature;") && header.contains("stretch_pitch"),
          QStringLiteral("the engine's interface version rises to 3 (temperature, pitch); the small voices' kinds are libqbvoice's"));
    check(!engine.contains("mtmd") && !engine.contains("llama_") && !engine.contains("synthPocket") && !engine.contains("loadPocket"),
          QStringLiteral("libqbai does not use llama.cpp or libmtmd any more"));
    const QByteArray cmake = readAll(sourceDir + QStringLiteral("/engines/qbai/CMakeLists.txt")), stage = readAll(sourceDir + QStringLiteral("/addons/ai-engine/stage.sh")),
                     checker = readAll(sourceDir + QStringLiteral("/tools/check-engine-package.py"));
    check(!cmake.contains("libllama") && !cmake.contains("libmtmd") && !stage.contains("libllama.so.1 ") && !stage.contains("libmtmd.so.1 ") && !checker.contains("\"libllama.so.1\"")
              && !checker.contains("\"libmtmd.so.1\""),
          QStringLiteral("libllama.so.1 and libmtmd.so.1 are not linked, staged or expected in the engine package"));
    check(!readAll(sourceDir + QStringLiteral("/tools/get-ai-engine.sh")).isEmpty() && !QFileInfo::exists(sourceDir + QStringLiteral("/addons/ai-engine/payload/engine/licenses/xxhash-BSD-2-Clause.txt")),
          QStringLiteral("(the pack's recipe is unchanged; the license texts of libmtmd's parts are no longer in the package)"));

    std::printf("== a setting of 0.99.0 that chose Pocket TTS or another size\n");
    for (const QString &old : {QStringLiteral("pocket-tts-en"), QStringLiteral("pocket-tts-fr"), QStringLiteral("qwen3-tts-0.6b-q8"), QStringLiteral("qwen3-tts-1.7b-q4"), QStringLiteral("nonsense")}) {
        {
            QSettings q;
            q.beginGroup(QStringLiteral("readaloud"));
            q.setValue(QStringLiteral("model"), old);
            q.setValue(QStringLiteral("rtf/") + old + QStringLiteral("/auto"), 2.5);
            q.setValue(QStringLiteral("voice"), QStringLiteral("male2"));
            q.endGroup();
        }
        const Settings s = Settings::load();
        QSettings q;
        q.beginGroup(QStringLiteral("readaloud"));
        check(s.model.isEmpty() && q.value(QStringLiteral("model")).toString().isEmpty() && (!isRetiredModel(old) || !q.contains(QStringLiteral("rtf/") + old + QStringLiteral("/auto")))
                  && s.voice == QLatin1String("male2"),
              QStringLiteral("a setting that chose \"%1\" switches to the one model (the rest of the settings stays, the measured speed of the gone model is forgotten)").arg(old));
        q.endGroup();
    }
    {
        QSettings q;
        q.beginGroup(QStringLiteral("readaloud"));
        q.setValue(QStringLiteral("model"), modelId());
        q.endGroup();
        check(Settings::load().model == modelId() || Settings::load().model.isEmpty(), QStringLiteral("a setting of the one model stays (or is the default)"));
    }
    {
        Settings s;
        s.emotion = 9;
        s.expression = 2;
        s.temperature = 7;
        s.seed = 99999999999LL;
        s.pitch = 0.1;
        s.sentencePauseMs = -5;
        s.paragraphPauseMs = 99999;
        s.innerPauseFactor = 100;
        s.save();
        const Settings b = Settings::load();
        check(b.emotion == 0 && b.expression == 0 && b.temperature == 2.0 && b.seed == 2147483647 && b.pitch == 0.5 && b.sentencePauseMs == 0 && b.paragraphPauseMs == 5000 && b.innerPauseFactor == 4.0,
              QStringLiteral("the new settings are kept in their ranges"));
        Settings g;
        g.temperature = 0.8;
        g.seed = 5;
        g.pitch = 1.2;
        g.sentencePauseMs = 300;
        g.paragraphPauseMs = 900;
        g.innerPauseFactor = 1.5;
        g.emotion = 4;
        g.expression = 2;
        g.save();
        const Settings c = Settings::load();
        check(c.temperature == 0.8 && c.seed == 5 && c.pitch == 1.2 && c.sentencePauseMs == 300 && c.paragraphPauseMs == 900 && c.innerPauseFactor == 1.5 && c.emotion == 4
                  && c.expression == 2 && c.point() == StylePoint{4, 2},
              QStringLiteral("... and kept as they are"));
        check(Settings().temperature == 0 && Settings().seed == -1 && Settings().point() == StylePoint{3, 3} && stylePoint(QStringLiteral("calm")) == StylePoint{3, 1}
                  && stylePoint(QStringLiteral("neutral")) == StylePoint{3, 3} && stylePoint(QStringLiteral("action")) == StylePoint{3, 5},
              QStringLiteral("the defaults (liveliness and seed unset) and the built-in styles as points of the grid: calm 3/1, neutral 3/3, action 3/5"));
        QSettings().remove(QStringLiteral("readaloud"));
    }
}

// ======================================================================================================== sentences and pauses (text)

static void textTests()
{
    std::printf("== what follows a piece of text\n");
    const QString text = QStringLiteral("One. Two, and \"three.\" Four\nFive, six");
    const QList<Span> sp = splitSentences(text);
    const QList<PauseKind> k = pauseKinds(text, sp);
    check(sp.size() == 4 && k.size() == 4 && k[0] == PauseKind::Sentence && k[1] == PauseKind::Sentence && k[2] == PauseKind::Paragraph && k[3] == PauseKind::Paragraph,
          QStringLiteral("a sentence ends with a sentence pause, a line break with a paragraph pause, the end of the text too"), QString::number(sp.size()));
    const QString cutText = QString(QStringLiteral("word, ")).repeated(60) + QStringLiteral("end.");
    const QList<Span> cut = splitSentences(cutText, 100);
    const QList<PauseKind> kc = pauseKinds(cutText, cut);
    bool middle = cut.size() > 2;
    for (int i = 0; i + 1 < cut.size(); ++i)
        middle = middle && kc[i] == PauseKind::None;
    check(middle && kc.last() == PauseKind::Paragraph, QStringLiteral("a long sentence cut at a comma gets no pause at the cut"));
    Settings s;
    s.sentencePauseMs = 111;
    s.paragraphPauseMs = 777;
    check(pauseMs(PauseKind::Sentence, s) == 111 && pauseMs(PauseKind::Paragraph, s) == 777 && pauseMs(PauseKind::None, s) == 0, QStringLiteral("pauseMs"));
    check(hasInnerPause(QStringLiteral("One, two.")) && hasInnerPause(QStringLiteral("Wait: now.")) && hasInnerPause(QString::fromUtf8("so \xe2\x80\x94 then")) && !hasInnerPause(QStringLiteral("Plain."))
              && !hasInnerPause(QStringLiteral("Cut here,")),
          QStringLiteral("hasInnerPause: a comma, colon or dash inside, not at the very end"));
}

// ======================================================================================================== the engine

struct Run {
    bool ok = false;
    QString error;
    QStringList spoken;
    QList<int> starts;
    long long frames = 0;
    bool waited = false;
    int calls = 0;
};

static Run readText(Session &session, const QString &text, const Settings &s, int timeoutMs = 20000)
{
    Run r;
    QSignalSpy fin(&session, &Session::finished), failed(&session, &Session::failed), sent(&session, &Session::sentence), wait(&session, &Session::waiting);
    r.ok = session.start(text, 0, s, &r.error);
    if (!r.ok)
        return r;
    const bool done = waitFor([&] { return !fin.isEmpty() || !failed.isEmpty(); }, timeoutMs);
    r.ok = done && failed.isEmpty() && fin.value(0).value(0).toBool();
    if (!failed.isEmpty())
        r.error = failed.value(0).value(0).toString();
    r.spoken = session.spokenTexts();
    for (const QList<QVariant> &e : sent)
        if (e.value(1).toInt() > 0)
            r.starts << e.value(0).toInt();
    r.frames = outWritten();
    for (const QList<QVariant> &e : wait)
        r.waited = r.waited || e.value(0).toBool();
    int calls = 0;
    g_lastSynth(nullptr, nullptr, nullptr, &calls);
    r.calls = calls;
    return r;
}

static void engineTests(const QString &W, const QString &fakeLib)
{
    using namespace readaloud;
    modelmem::ModelMemory &mm = modelmem::ModelMemory::instance();
    ai::Engine &engine = ai::Engine::instance();
    auto install = [&](const QString &id) {
        writeFile(ai::modelDir(id) + QStringLiteral("/talker.gguf"), QByteArray(2000, 'm'));
        writeFile(ai::modelDir(id) + QStringLiteral("/tok.gguf"), QByteArray(500, 't'));
        writeFile(ai::modelDir(id) + QStringLiteral("/.checked"), "ok");
    };

    std::printf("== the model state for the Play button, the files of removed models\n");
    QString why;
    check(!modelUsable(&why) && why.contains(QLatin1String("engine")), QStringLiteral("no engine installed: not usable, the reason names the engine"), why);
    qputenv("QB_AI_ENGINE_LIB", fakeLib.toUtf8());
    check(!modelUsable(&why) && why.contains(QLatin1String("model")), QStringLiteral("the engine but not the model: not usable, the reason names the model"), why);
    install(modelId());
    check(modelUsable(&why) && why.isEmpty() && !engine.isLoaded(), QStringLiteral("engine and model installed: usable (and nothing was loaded to find out)"), why);
    {
        QDir(ai::modelDir(modelId())).removeRecursively();
        check(!modelUsable(), QStringLiteral("the model removed: not usable again"));
        install(modelId());
        QFile::remove(ai::modelDir(modelId()) + QStringLiteral("/.checked"));
        check(!modelUsable(), QStringLiteral("a model whose download was not checked is not usable"));
        writeFile(ai::modelDir(modelId()) + QStringLiteral("/.checked"), "ok");
        check(modelUsable(), QStringLiteral("... and usable once it is"));
    }
    {
        check(removedModelFiles().isEmpty(), QStringLiteral("no files of removed models yet"));
        writeFile(ai::modelDir(QStringLiteral("pocket-tts-en")) + QStringLiteral("/pocket-tts.gguf"), QByteArray(100, 'p'));
        writeFile(ai::modelDir(QStringLiteral("pocket-tts-en")) + QStringLiteral("/sub/mmproj.gguf"), QByteArray(40, 'q'));
        writeFile(ai::modelDir(QStringLiteral("kokoro-en")) + QStringLiteral("/kokoro.onnx"), QByteArray(300, 'r'));   // (gone with 0.102.0)
        writeFile(ai::modelDir(QStringLiteral("qwen3-tts-1.7b-q4")) + QStringLiteral("/talker.gguf"), QByteArray(500, 's'));
        const QList<RemovedFile> list = removedModelFiles();
        qint64 total = 0;
        QStringList owners;
        for (const RemovedFile &f : list) {
            total += f.size;
            owners << f.model;
        }
        owners.removeDuplicates();
        owners.sort();
        check(list.size() == 4 && total == 940 && owners == QStringList({QStringLiteral("kokoro-en"), QStringLiteral("pocket-tts-en"), QStringLiteral("qwen3-tts-1.7b-q4")}),
              QStringLiteral("the files of the removed models are listed with path and size, not those of the one model (%1 files, %2 bytes)").arg(list.size()).arg(total));
        bool inside = true;
        for (const RemovedFile &f : list)
            inside = inside && f.path.startsWith(ai::modelsRoot() + QLatin1Char('/')) && QFileInfo::exists(f.path);
        check(inside && QFileInfo::exists(ai::modelDir(modelId()) + QStringLiteral("/talker.gguf")), QStringLiteral("... all below the models folder"));
        QList<RemovedFile> some = list;
        some.append({ai::modelDir(modelId()) + QStringLiteral("/talker.gguf"), 2000, modelId()});   // not a removed model's: refused
        some.append({W + QStringLiteral("/outside.txt"), 1, QStringLiteral("x")});
        writeFile(W + QStringLiteral("/outside.txt"), "keep");
        QString err;
        check(removeRemovedFiles(some, &err) && removedModelFiles().isEmpty() && !QFileInfo::exists(ai::modelDir(QStringLiteral("pocket-tts-en")))
                  && QFileInfo::exists(ai::modelDir(modelId()) + QStringLiteral("/talker.gguf")) && QFileInfo::exists(W + QStringLiteral("/outside.txt")),
              QStringLiteral("removing them removes the files and their folders, and touches nothing else (a path that is not listed is refused)"), err);
    }

    // ---- the voice pack of 0.99.0 and the style pack
    const QString vdir = voicesDir(QStringLiteral("en"));
    for (const QString &st : {QStringLiteral("calm"), QStringLiteral("neutral"), QStringLiteral("action")}) {
        const int n = st == QLatin1String("calm") ? 240 : st == QLatin1String("neutral") ? 300 : 360;
        writeFile(vdir + QStringLiteral("/female1-") + st + QStringLiteral(".wav"), wavFile(24000, n));
        writeFile(vdir + QStringLiteral("/female1-") + st + QStringLiteral(".txt"), QByteArray("Voice pack text ") + st.toUtf8());
    }
    ai::Catalog catalog;
    {
        QString err;
        catalog = ai::Catalog::fromJson(readAll(QStringLiteral(QB_TEST_SOURCE_DIR) + QStringLiteral("/resources/ai/models.json")), &err);
    }
    const ai::CatalogModel *model = ai::Catalog::builtIn().model(modelId());
    check(model != nullptr, QStringLiteral("(the one model is in the checks' catalog)"));
    if (!model)
        return;

    std::printf("== reading with the fake engine: settings reach the engine\n");
    Session::forgetModels();
    mm.reset();
    Session session;
    Settings base;
    base.language = QStringLiteral("en");
    base.sentencePauseMs = 0;
    base.paragraphPauseMs = 0;
    g_outScale(200);
    {
        Run r = readText(session, QStringLiteral("One short sentence."), base);
        check(r.ok, QStringLiteral("(the fake engine reads one sentence)"), r.error);
        int size = 0, calls = 0;
        double temp = -9;
        long long seed = -9;
        g_lastSynth(&size, &temp, &seed, &calls);
        check(size >= int(sizeof(qbai_synth_params)) && temp == 0.0 && seed == -1, QStringLiteral("temperature unset: the engine gets 0 (its own default); seed unset: -1 (random)"),
              QStringLiteral("size %1 temperature %2 seed %3").arg(size).arg(temp).arg(seed));
        Settings s = base;
        s.temperature = 0.65;
        s.seed = 4242;
        r = readText(session, QStringLiteral("One short sentence."), s);
        g_lastSynth(&size, &temp, &seed, &calls);
        check(r.ok && std::fabs(temp - 0.65) < 1e-6 && seed == 4242, QStringLiteral("temperature 0.65 and the fixed seed 4242 reach the engine"), QStringLiteral("temperature %1 seed %2").arg(temp).arg(seed));
    }
    {
        // the same seed gives the same audio, another seed another, no seed a different one each time (the fake's phase follows the seed)
        ai::Model *m = Session::modelFor(modelId(), &mm, true);
        QString err;
        check(m && m->isLoaded(), QStringLiteral("(the model is loaded)"));
        auto speak = [&](qint64 seed, double temperature) {
            QVector<float> pcm;
            ai::SynthOptions o;
            o.seed = seed;
            o.temperature = temperature;
            ai::Voice v;
            m->synthesize(QStringLiteral("Same words."), QStringLiteral("en"), v, nullptr, nullptr, &pcm, &err, o);
            return pcm;
        };
        const QVector<float> a = speak(7, 0.7), b = speak(7, 0.7), c = speak(8, 0.7), d = speak(-1, 0), e = speak(-1, 0);
        check(!a.isEmpty() && a == b, QStringLiteral("the same seed twice: the same audio, sample by sample (%1 samples)").arg(a.size()));
        check(a != c && d != e, QStringLiteral("another seed, and no seed twice: other audio"));
    }
    {
        // pitch reaches Sonic through interface version 3
        Settings s = base;
        s.pitch = 1.25;
        s.speed = QStringLiteral("fast");
        Run r = readText(session, QStringLiteral("A pitched sentence."), s);
        check(r.ok && std::fabs(g_lastPitch() - 1.25) < 1e-9, QStringLiteral("pitch 1.25 reaches Sonic (interface version 3's stretch_pitch)"), r.error);
    }

    std::printf("== the pauses (lengths measured in the sound that reaches the output)\n");
    {
        qputenv("QBAI_FAKE_TAIL_MS", "500");   // the model's own silence at the end of a sentence: cut to 60 ms
        Settings a = base, b = base;
        b.sentencePauseMs = 500;
        const QString text = QStringLiteral("One. Two. Three.");
        const Run ra = readText(session, text, a), rb = readText(session, text, b);
        check(ra.ok && rb.ok && rb.frames - ra.frames == 2 * 12000, QStringLiteral("a sentence pause of 500 ms: 12,000 frames after each of the two sentences that a sentence follows (the last ends the text)"),
              QStringLiteral("%1 frames more").arg(rb.frames - ra.frames));
        // the model's silence is cut: 3 pieces of (chars x 50 ms) + 60 ms
        const long long expect = (4 + 4 + 6) * 1200LL + 3 * 1440;
        check(ra.frames == expect, QStringLiteral("... and without pauses the sound is the speech and 60 ms after each piece (the model's 500 ms are cut away)"), QStringLiteral("%1 frames, %2 expected").arg(ra.frames).arg(expect));
        Settings c = base, d = base;
        d.paragraphPauseMs = 700;
        const QString paras = QStringLiteral("One.\nTwo.\nThree.");
        const Run rc = readText(session, paras, c), rd = readText(session, paras, d);
        check(rc.ok && rd.ok && rd.frames - rc.frames == 3 * 16800, QStringLiteral("a paragraph pause of 700 ms: 16,800 frames after each of three paragraphs (the last too)"),
              QStringLiteral("%1 frames more").arg(rd.frames - rc.frames));
        Settings e = base;
        e.sentencePauseMs = 300;
        e.paragraphPauseMs = 900;
        const Run re = readText(session, QStringLiteral("One. Two.\nThree."), e), rf = readText(session, QStringLiteral("One. Two.\nThree."), base);
        check(re.ok && rf.ok && re.frames - rf.frames == 7200 + 21600 + 21600, QStringLiteral("both together: 300 ms after \"One.\", 900 ms after the paragraph \"Two.\" and 900 ms after the end"),
              QStringLiteral("%1 frames more").arg(re.frames - rf.frames));
        // a pause is real time: the speed does not stretch it
        Settings f = base, g = base;
        f.speed = g.speed = QStringLiteral("fast");
        g.sentencePauseMs = 500;
        const Run rg = readText(session, text, g), rh = readText(session, text, f);
        check(rg.ok && rh.ok && rg.frames - rh.frames == 2 * 12000, QStringLiteral("the speed does not change the length of a pause"), QStringLiteral("%1").arg(rg.frames - rh.frames));
        qunsetenv("QBAI_FAKE_TAIL_MS");
    }
    {
        // inside a sentence: the fake's comma is 400 ms of silence
        qputenv("QBAI_FAKE_COMMA_GAP_MS", "400");
        Settings a = base, b = base, c = base;
        b.innerPauseFactor = 2.0;
        c.innerPauseFactor = 0.5;
        const QString text = QStringLiteral("One, two three.");
        const Run ra = readText(session, text, a), rb = readText(session, text, b), rc = readText(session, text, c);
        check(ra.ok && rb.ok && rc.ok && rb.frames - ra.frames == 9600 && ra.frames - rc.frames == 4800, QStringLiteral("the gap at the comma: x2 adds 400 ms, x0.5 takes 200 ms away (the model's 400 ms gap is found in the audio)"),
              QStringLiteral("+%1 -%2 frames").arg(rb.frames - ra.frames).arg(ra.frames - rc.frames));
        const Run rd = readText(session, QStringLiteral("One two three."), b), re = readText(session, QStringLiteral("One two three."), a);
        check(rd.ok && re.ok && rd.frames == re.frames, QStringLiteral("a sentence without a comma, colon or dash is not touched"));
        qunsetenv("QBAI_FAKE_COMMA_GAP_MS");
    }

    std::printf("== the reference clips: the style pack, and the 0.99.0 clips until it is installed\n");
    {
        char clipText[200] = {};
        char said[200] = {};
        Settings s = base;
        s.style = QStringLiteral("calm");
        Run r = readText(session, QStringLiteral("Calm words."), s);
        long long clip = g_lastVoice(clipText, sizeof clipText, said, sizeof said);
        check(r.ok && clip == 240 && QString::fromUtf8(clipText) == QLatin1String("Voice pack text calm"), QStringLiteral("without a style pack: the voice pack's clip of the style is the reference (Calm: 240 samples, its text)"), QString::number(clip));
        check(!stylePackInstalled(QStringLiteral("en")) && styleClipFile(QStringLiteral("en"), QStringLiteral("female1"), {3, 3}).isEmpty() && !pointAvailability(model, QStringLiteral("en"), QStringLiteral("female1"), {2, 4}).ok
                  && pointAvailability(model, QStringLiteral("en"), QStringLiteral("female1"), {3, 5}).ok,
              QStringLiteral("... a point of the grid outside the three styles is not available yet, the built-in ones are"));
        // the style pack: two clips and the index
        const QString zip = W + QStringLiteral("/styles-en.zip");
        {
            ZipWriter zw(zip);
            zw.addFile(QStringLiteral("female1-e3x3.wav"), wavFile(24000, 480));
            zw.addFile(QStringLiteral("female1-e2x4.wav"), wavFile(24000, 960));
            zw.addFile(QStringLiteral("female1-e3x1.wav"), wavFile(24000, 120));
            zw.addFile(QStringLiteral("styles.json"), QJsonDocument(QJsonObject{{"format", 1}, {"text", "The reference text of every clip."},
                                                                               {"presets", QJsonObject{{"calm", QJsonObject{{"emotion", 3}, {"expression", 1}}}}}}).toJson());
            zw.close();
        }
        QString err;
        check(installStylePack(zip, QStringLiteral("en"), &err) && stylePackInstalled(QStringLiteral("en")), QStringLiteral("the style pack unpacks into its folder"), err);
        check(styleClipText(QStringLiteral("en")) == QLatin1String("The reference text of every clip."), QStringLiteral("its index gives the text of the clips"));
        s.style = QStringLiteral("neutral");
        r = readText(session, QStringLiteral("Neutral words."), s);
        clip = g_lastVoice(clipText, sizeof clipText, said, sizeof said);
        check(r.ok && clip == 480 && QString::fromUtf8(clipText) == QLatin1String("The reference text of every clip."), QStringLiteral("with the style pack: Neutral reads with the clip of emotion 3 / expression 3 (480 samples, the pack's text)"), QString::number(clip));
        s.style = QStringLiteral("calm");
        r = readText(session, QStringLiteral("Calm words."), s);
        clip = g_lastVoice(clipText, sizeof clipText, said, sizeof said);
        check(r.ok && clip == 120, QStringLiteral("Calm is the point 3/1 of the pack (120 samples, not the voice pack's 240)"), QString::number(clip));
        s.style = QStringLiteral("action");
        r = readText(session, QStringLiteral("Action words."), s);
        clip = g_lastVoice(clipText, sizeof clipText, said, sizeof said);
        check(r.ok && clip == 360, QStringLiteral("Action is 3/5: this pack has no such clip, so the voice pack's one is the fallback (360 samples)"), QString::number(clip));
        s.emotion = 2;
        s.expression = 4;
        r = readText(session, QStringLiteral("A point of the grid."), s);
        clip = g_lastVoice(clipText, sizeof clipText, said, sizeof said);
        check(r.ok && clip == 960 && pointAvailability(model, QStringLiteral("en"), QStringLiteral("female1"), {2, 4}).ok, QStringLiteral("emotion 2 / expression 4 reads with that clip (960 samples)"), QString::number(clip));
        {
            // rc8 (item 221): a voice that gives nothing at all after its clip with the clip's text (Qwen3-TTS 1.7B and "Yes.") reads the
            // sentence with the clip alone, the voice's sound without the text
            Settings t = base;
            t.style = QStringLiteral("neutral");
            const Run plain = readText(session, QStringLiteral("Yes."), t);
            qputenv("QBAI_FAKE_EMPTY_WITH_CLIP_TEXT", "1");
            const Run saved = readText(session, QStringLiteral("Yes."), t);
            clip = g_lastVoice(clipText, sizeof clipText, said, sizeof said);
            qunsetenv("QBAI_FAKE_EMPTY_WITH_CLIP_TEXT");
            check(plain.ok && saved.ok && plain.frames >= 4800 && saved.frames == plain.frames && clip == 480 && clipText[0] == 0,
                  QStringLiteral("221: a voice that gives nothing after its clip with the text reads \"Yes.\" with the clip alone (its sound, without the text)"),
                  QStringLiteral("%1 frames, %2 without the clip's text; clip %3, text \"%4\"").arg(plain.frames).arg(saved.frames).arg(clip).arg(QString::fromUtf8(clipText)));
        }
        // a pack with a stranger inside is refused whole
        const QString bad = W + QStringLiteral("/styles-bad.zip");
        {
            ZipWriter zw(bad);
            zw.addFile(QStringLiteral("female1-e1x1.wav"), wavFile(24000, 100));
            zw.addFile(QStringLiteral("../evil.wav"), wavFile(24000, 100));
            zw.close();
        }
        const QStringList before = QDir(stylesDir(QStringLiteral("en"))).entryList(QDir::Files, QDir::Name);
        check(!installStylePack(bad, QStringLiteral("en"), &err) && QDir(stylesDir(QStringLiteral("en"))).entryList(QDir::Files, QDir::Name) == before,
              QStringLiteral("a style pack with a file that does not belong to it is refused, and nothing changes"), err);
        check(languageHasVoice(QStringLiteral("en"), catalog) && stylePackNames().size() == 151, QStringLiteral("a language with a style pack has a voice (151 names: 150 clips and the index)"));
        removeVoicePacksIfNoQwen();
        check(stylePackInstalled(QStringLiteral("en")) && voicePackInstalled(QStringLiteral("en")), QStringLiteral("(the packs stay while the model is installed)"));
    }

    std::printf("== the pronunciation list in a reading; read ahead and waiting\n");
    {
        Settings s = base;
        session.setPronunciations({{QStringLiteral("Hermione"), QStringLiteral("Her my oh nee")}});
        const QString text = QStringLiteral("Hermione came in. Then hermione left again.");
        g_outScale(5);   // slow enough that every sentence is seen playing
        const Run r = readText(session, text, s);
        g_outScale(200);
        check(r.ok && r.spoken == QStringList({QStringLiteral("Her my oh nee came in."), QStringLiteral("Then Her my oh nee left again.")}),
              QStringLiteral("the engine gets the respelled sentences"), r.spoken.join(QLatin1Char('|')));
        check(r.starts == QList<int>({0, int(text.indexOf(QLatin1String("Then")))}), QStringLiteral("... and the sentences' places are still the document's"), QString::number(r.starts.value(0)));
        char clipText[10] = {};
        char said[200] = {};
        g_lastVoice(clipText, sizeof clipText, said, sizeof said);
        check(QString::fromUtf8(said) == QLatin1String("Then Her my oh nee left again."), QStringLiteral("the last text the engine got is the respelled one"), QString::fromUtf8(said));
        session.setPronunciations({});
        const Run r2 = readText(session, text, s);
        check(r2.ok && r2.spoken.first() == QLatin1String("Hermione came in."), QStringLiteral("an emptied list: the text goes as it is"));
    }
    {
        // the playing outpaces the speech: the program says it waits, and goes on
        qputenv("QBAI_FAKE_SLOW_MS", "30");
        g_outScale(60);
        const Run r = readText(session, QStringLiteral("Alpha is first. Beta is second. Gamma is third. Delta is fourth. Epsilon is fifth."), base, 30000);
        check(r.ok && r.waited, QStringLiteral("when the speech falls behind the playing, waiting(true) is told (and the reading goes on to its end)"));
        check(session.lookAhead().ahead == 2 && session.maxAhead() <= 2, QStringLiteral("a few sentences are made ahead, never the whole text (at most %1 ahead)").arg(session.maxAhead()));
        qunsetenv("QBAI_FAKE_SLOW_MS");
        g_outScale(200);
        const Run quick = readText(session, QStringLiteral("Alpha is first. Beta is second."), base);
        check(quick.ok && !session.isWaiting(), QStringLiteral("no waiting message at the end of a reading"));
    }

    std::printf("== 0.109.1 (item 408): the volume of a reading, changed while it reads\n");
    {
        double peak = 0, rms = 0;
        int stopped = 0, paused = 0;
        auto level = [&] {
            g_outLevel(&peak, &rms);
            g_outStats(nullptr, nullptr, &paused, &stopped, nullptr, nullptr);
        };
        const QString text = QStringLiteral("Alpha is first. Beta is second. Gamma is third. Delta is fourth. Epsilon is fifth. Zeta is sixth.");
        Settings s = base;
        s.volume = 100;
        QSignalSpy fin(&session, &Session::finished), sent(&session, &Session::sentence);
        g_outScale(1);   // (played at real speed: the sound written ahead is still queued when the volume changes)
        check(session.start(text, 0, s, nullptr) && session.volume() == 100, QStringLiteral("(a reading starts at its settings' volume, 100 %)"));
        check(waitFor([&] { level(); return rms > 0.001; }, 15000), QStringLiteral("(its first sentences are written)"));
        const double rms100 = rms;
        session.setVolume(200);
        level();
        const double rms200 = rms, peak200 = peak;
        check(stopped == 1 && rms200 > rms100 * 1.5 && peak200 <= 0.8915,
              QStringLiteral("a change to 200 % while it reads: what is queued is written anew, louder at once, the peaks held at -1 dBFS by the limiter"),
              QStringLiteral("stopped %1, loudness %2 -> %3, peak %4").arg(stopped).arg(rms100, 0, 'f', 4).arg(rms200, 0, 'f', 4).arg(peak200, 0, 'f', 3));
        session.pause();
        session.setVolume(50);
        level();
        check(session.state() == Session::Paused && paused == 1 && rms > 0 && rms < rms100 * 0.7,
              QStringLiteral("a change while paused: the rest is queued again, quieter, and the reading stays paused"),
              QStringLiteral("state %1, paused %2, loudness %3").arg(int(session.state())).arg(paused).arg(rms, 0, 'f', 4));
        session.setVolume(0);
        level();
        check(rms < rms100 * 0.05, QStringLiteral("at 0 % what is queued is silent (but for the 10 ms going over)"), QString::number(rms, 'f', 5));
        session.setVolume(100);
        session.resume();
        g_outScale(5);   // (slow enough that every sentence is seen playing: the marks follow the refilled output's clock)
        check(waitFor([&] { return !fin.isEmpty(); }, 30000) && fin.value(0).value(0).toBool(),
              QStringLiteral("the reading goes on to its end after the changes"));
        g_outScale(200);
        QList<int> marked;
        for (const QList<QVariant> &e : sent)
            if (e.value(1).toInt() > 0 && !marked.contains(e.value(0).toInt()))
                marked << e.value(0).toInt();
        check(marked.size() == 6, QStringLiteral("... and every sentence was marked once it played, in order (%1 of 6)").arg(marked.size()),
              QString::number(marked.size()));
        Settings next = base;
        next.volume = 100;
        session.setVolume(30);   // (no reading: it changes nothing; the next reading starts with its settings' volume)
        const Run again = readText(session, QStringLiteral("One more."), next);
        check(again.ok && session.volume() == 100, QStringLiteral("the next reading starts at its own settings' volume"));
    }
}

// ======================================================================================================== one real-model check

static void realTests(const QString &buildDir)
{
    std::printf("== one sentence with the real model\n");
    const QString dir = qEnvironmentVariable("QB_V0100C_REAL_DIR"), clipFile = qEnvironmentVariable("QB_V0100C_REAL_CLIP");
    const QString lib = buildDir + QStringLiteral("/qbai/" QB_TEST_QBAI "");
    const QString talker = dir + QStringLiteral("/talker.gguf"), tokenizer = dir + QStringLiteral("/tokenizer-12hz-Q8_0.gguf");
    if (dir.isEmpty() || !QFileInfo::exists(talker) || !QFileInfo::exists(tokenizer) || clipFile.isEmpty() || !QFileInfo::exists(clipFile) || !QFileInfo::exists(lib)) {
        info(QStringLiteral("SKIP  (real model) QB_V0100C_REAL_DIR (talker.gguf and tokenizer-12hz-Q8_0.gguf of qwen3-tts-1.7b-q8), QB_V0100C_REAL_CLIP (a reference .wav) and %1 are needed; "
                            "this check runs on a computer with 12 GB of memory").arg(lib));
        return;
    }
    qputenv("QB_AI_ENGINE_LIB", lib.toUtf8());
    ai::Engine::instance().unloadForTests();
    QString err;
    check(ai::Engine::instance().ensureLoaded(&err), QStringLiteral("(the real engine loads)"), err);
    ai::Model model(QStringLiteral("read-aloud:real"));
    ai::ModelFiles files;
    files.kind = QBAI_TTS_QWEN;
    files.model = talker;
    files.extra = tokenizer;
    files.name = QStringLiteral("Qwen3-TTS 1.7B");
    check(model.load(files, QStringLiteral("cpu"), &err), QStringLiteral("(the model loads)"), err);
    ai::Voice voice;
    check(readWav(clipFile, &voice.clip, &voice.clipRate), QStringLiteral("(the reference clip is read)"));
    voice.clipText = qEnvironmentVariable("QB_V0100C_REAL_CLIP_TEXT");
    ai::SynthOptions options;
    options.temperature = 0.8;
    options.seed = 7;
    QVector<float> a, b;
    const bool ok1 = model.synthesize(QStringLiteral("This is one short sentence."), QStringLiteral("en"), voice, nullptr, nullptr, &a, &err, options);
    const bool ok2 = model.synthesize(QStringLiteral("This is one short sentence."), QStringLiteral("en"), voice, nullptr, nullptr, &b, &err, options);
    double sum = 0;
    for (float x : a)
        sum += double(x) * x;
    const double seconds = a.size() / 24000.0, rms = a.isEmpty() ? 0 : std::sqrt(sum / a.size());
    check(ok1 && ok2 && seconds > 0.8 && seconds < 15 && rms > 0.005, QStringLiteral("the 1.7B Q8 model reads one sentence with a reference clip, temperature 0.8 and seed 7 (%1 s of speech, loudness %2)").arg(seconds, 0, 'f', 1).arg(rms, 0, 'f', 3), err);
    info(QStringLiteral("(the same seed twice: %1)").arg(a == b ? QStringLiteral("the same audio") : QStringLiteral("%1 and %2 samples, not the same audio").arg(a.size()).arg(b.size())));
    model.unload();
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + QLatin1String("/run")).toUtf8());
    QDir().mkpath(home.path() + QLatin1String("/run"));
    QFile::setPermissions(home.path() + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_NO_DIALOGS", "1");
    const QString work = home.path() + QStringLiteral("/work");
    QDir().mkpath(work);
    // the catalog of the engine checks: the one model (small files), its packs
    const QString catalogFile = work + QStringLiteral("/catalog.json");
    qputenv("QB_AI_CATALOG", catalogFile.toUtf8());
    {
        QJsonArray langs{"en", "de", "es", "fr", "pt", "it", "ru"};
        const QJsonObject model{{"id", "qwen3-tts-1.7b-q8"}, {"title", "Qwen3-TTS 1.7B (8-bit)"}, {"kinds", QJsonArray{"tts"}}, {"engine", "qwen3-tts"}, {"languages", langs},
                                {"memoryMB", 80}, {"sizeMB", 2}, {"model", "talker.gguf"}, {"extra", "tok.gguf"}, {"license", "Apache-2.0"},
                                {"files", QJsonArray{QJsonObject{{"name", "talker.gguf"}, {"asset", "t"}, {"size", 2000}, {"sha256", QString(64, QLatin1Char('0'))}},
                                                     QJsonObject{{"name", "tok.gguf"}, {"asset", "k"}, {"size", 500}, {"sha256", QString(64, QLatin1Char('0'))}}}}};
        const QJsonObject styles{{"id", "styles-en"}, {"title", "Styles"}, {"kinds", QJsonArray{"stylepack"}}, {"engine", ""}, {"languages", QJsonArray{"en"}}, {"sizeMB", 1},
                                 {"model", "read-aloud-styles-en.zip"}, {"files", QJsonArray{QJsonObject{{"name", "read-aloud-styles-en.zip"}, {"asset", "s"}, {"size", 10}, {"sha256", QString(64, QLatin1Char('0'))}}}}};
        writeFile(catalogFile, QJsonDocument(QJsonObject{{"format", 1}, {"release", "models-6"}, {"models", QJsonArray{model, styles}}}).toJson());
    }
    const QString fakeLib = QStringLiteral(QB_TEST_BUILD_DIR) + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI "");
    QLibrary fake(fakeLib);
    g_outStats = reinterpret_cast<OutStats>(fake.resolve("qbai_fake_out_stats"));
    g_outScale = reinterpret_cast<OutScale>(fake.resolve("qbai_fake_out_set_scale"));
    g_outLevel = reinterpret_cast<OutLevel>(fake.resolve("qbai_fake_out_level"));
    g_lastSynth = reinterpret_cast<LastSynth>(fake.resolve("qbai_fake_last_synth"));
    g_lastVoice = reinterpret_cast<LastVoice>(fake.resolve("qbai_fake_last_voice"));
    g_lastPitch = reinterpret_cast<LastPitch>(fake.resolve("qbai_fake_last_pitch"));
    if (!g_outStats || !g_outScale || !g_outLevel || !g_lastSynth || !g_lastVoice || !g_lastPitch) {
        std::printf("FAIL  (the fake engine's functions)\n");
        return 1;
    }
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100cTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100cTest"));
    QGuiApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    Config::forceAndroid(0);

    textTests();
    audioTests();
    pronunciationTests();
    catalogTests(QStringLiteral(QB_TEST_SOURCE_DIR));
    projectTests(work);
    engineTests(work, fakeLib);
    realTests(QStringLiteral(QB_TEST_BUILD_DIR));
    std::printf("%d failure(s)\n", failures);
    return failures;
}
