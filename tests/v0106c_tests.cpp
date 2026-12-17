// Read Aloud with the real voices, every voice of every model (0.106.2, items 221 and 275). A real-model check
// (tools/real-model-checks.sh): it needs the published models in QB_V0106C_REAL_DIR (the folders the script fills: pocket-<lang>,
// phonon-en, qwen (1.7B), qwen06 (0.6B), packs/ with the voice and style packs of every language) and the engines (QB_V0106C_REAL_LIB:
// libqbvoice for the small voices; <build>/qbai for Qwen3-TTS). Without them every check is a SKIP line.
//   - 221: every voice of every model reads a set of sentences (a one-word one, a question, numbers and a date, a long one, dialogue
//     in quotation marks, a sentence with a name) in each of its languages, and every sentence gives sound (Pocket TTS, Portuguese,
//     Female 1 once gave none for a sentence)
//   - 275: every voice's loudness, measured as Read Aloud plays it (the voice's gain of the catalog applied as the program applies it):
//     the integrated loudness of its sentences after ITU-R BS.1770 (K-weighting, gating) is -21 LUFS within 2 LU (item 204 set the gains
//     by measuring one sentence per voice); one line per voice with its loudness
// QB_V0106C_ONLY=<model ids, comma-separated>: only these models; QB_V0106C_SENTENCES=<n>: the first n sentences per language;
// QB_V0106C_VOICES=<lang:voice, comma-separated>: only these voices of Qwen3-TTS (en:female1); QB_V0106C_DIAG=1: for a sentence
// without speech, INFO lines with each take's length and peak and what another way of making it gives.
#include "engine_names.h"
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/ModelMemory.h"
#include "core/ReadAloud.h"
#include "core/ReadAloudAudio.h"
#include "core/VoiceEngine.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace qb;
using namespace qb::readaloud;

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
static void info(const QString &s)
{
    std::printf("%s\n", qPrintable(s));
    std::fflush(stdout);
}

// ---------------------------------------------------------------- the loudness after ITU-R BS.1770-4

namespace {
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
Biquad shelf(double fs)
{
    const double A = std::pow(10.0, 4.0 / 40.0), w = 2 * M_PI * 1500.0 / fs, al = std::sin(w) / (2 * M_SQRT1_2), c = std::cos(w), s = std::sqrt(A);
    const double a0 = (A + 1) - (A - 1) * c + 2 * s * al;
    Biquad q;
    q.b0 = A * ((A + 1) + (A - 1) * c + 2 * s * al) / a0;
    q.b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0;
    q.b2 = A * ((A + 1) + (A - 1) * c - 2 * s * al) / a0;
    q.a1 = 2 * ((A - 1) - (A + 1) * c) / a0;
    q.a2 = ((A + 1) - (A - 1) * c - 2 * s * al) / a0;
    return q;
}
Biquad highPass(double fs)
{
    const double w = 2 * M_PI * 38.0 / fs, al = std::sin(w) / (2 * 0.5), c = std::cos(w), a0 = 1 + al;
    Biquad q;
    q.b0 = (1 + c) / 2 / a0;
    q.b1 = -(1 + c) / a0;
    q.b2 = (1 + c) / 2 / a0;
    q.a1 = -2 * c / a0;
    q.a2 = (1 - al) / a0;
    return q;
}
} // namespace

// the integrated loudness (LUFS) of a mono signal; -100 when it has no block above the absolute gate
static double lufs(const QVector<float> &pcm, double fs)
{
    Biquad s = shelf(fs), h = highPass(fs);
    QVector<double> y(pcm.size());
    for (int i = 0; i < pcm.size(); ++i)
        y[i] = h.run(s.run(pcm[i]));
    const int block = int(0.4 * fs), stepLen = int(0.1 * fs);
    QVector<double> z;
    for (int start = 0; start + block <= y.size(); start += stepLen) {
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

// the length of the speech in a piece: the 10 ms frames louder than -40 dBFS
static double speechSeconds(const QVector<float> &pcm, double fs)
{
    const int frame = int(0.01 * fs);
    int loudFrames = 0;
    for (int start = 0; start + frame <= pcm.size(); start += frame) {
        double sum = 0;
        for (int i = start; i < start + frame; ++i)
            sum += double(pcm[i]) * pcm[i];
        if (std::sqrt(sum / frame) > 0.01)
            ++loudFrames;
    }
    return loudFrames * 0.01;
}

// ---------------------------------------------------------------- the sentences

static QStringList sentencesOf(const QString &lang)
{
    // a one-word sentence, a question, numbers and a date, a long sentence, dialogue in quotation marks, a sentence with a name
    static const QHash<QString, QStringList> all = {
        {QStringLiteral("en"), {QStringLiteral("Yes."), QStringLiteral("Where did the keeper go when the lamp went out?"),
                                QStringLiteral("On the 14th of March 1912 she wrote 37 letters."),
                                QStringLiteral("The fog lay on the river like a held breath, and the boats waited at the landing until the bell of the harbour rang for the morning tide."),
                                QStringLiteral("\"Stay,\" he said. \"Please, stay.\""), QStringLiteral("Mara counted the posts of the landing, one to nine.")}},
        {QStringLiteral("de"), {QStringLiteral("Ja."), QStringLiteral("Wohin ging der Wärter, als die Lampe erlosch?"),
                                QStringLiteral("Am 14. März 1912 schrieb sie 37 Briefe."),
                                QStringLiteral("Der Nebel lag auf dem Fluss wie ein angehaltener Atem, und die Boote warteten am Steg, bis die Glocke des Hafens zur Morgenflut läutete."),
                                QStringLiteral("„Bleib“, sagte er. „Bitte, bleib.“"), QStringLiteral("Mara zählte die Pfosten des Stegs, eins bis neun.")}},
        {QStringLiteral("fr"), {QStringLiteral("Oui."), QStringLiteral("Où est allé le gardien quand la lampe s'est éteinte ?"),
                                QStringLiteral("Le 14 mars 1912, elle a écrit 37 lettres."),
                                QStringLiteral("Le brouillard reposait sur la rivière comme un souffle retenu, et les bateaux attendaient au quai jusqu'à ce que la cloche du port sonne la marée du matin."),
                                QStringLiteral("« Reste », dit-il. « S'il te plaît, reste. »"), QStringLiteral("Mara compta les poteaux du quai, de un à neuf.")}},
        {QStringLiteral("es"), {QStringLiteral("Sí."), QStringLiteral("¿Adónde fue el guardián cuando se apagó la lámpara?"),
                                QStringLiteral("El 14 de marzo de 1912 escribió 37 cartas."),
                                QStringLiteral("La niebla yacía sobre el río como un aliento contenido, y los botes esperaban en el muelle hasta que la campana del puerto llamó a la marea de la mañana."),
                                QStringLiteral("«Quédate», dijo él. «Por favor, quédate.»"), QStringLiteral("Mara contó los postes del muelle, del uno al nueve.")}},
        {QStringLiteral("it"), {QStringLiteral("Sì."), QStringLiteral("Dove andò il guardiano quando la lampada si spense?"),
                                QStringLiteral("Il 14 marzo 1912 scrisse 37 lettere."),
                                QStringLiteral("La nebbia giaceva sul fiume come un respiro trattenuto, e le barche aspettavano al pontile finché la campana del porto non suonò per la marea del mattino."),
                                QStringLiteral("«Resta», disse lui. «Ti prego, resta.»"), QStringLiteral("Mara contò i pali del pontile, da uno a nove.")}},
        {QStringLiteral("pt"), {QStringLiteral("Sim."), QStringLiteral("Para onde foi o faroleiro quando a lâmpada se apagou?"),
                                QStringLiteral("Em 14 de março de 1912 ela escreveu 37 cartas."),
                                QStringLiteral("A neblina pousava sobre o rio como um fôlego contido, e os barcos esperavam no cais até que o sino do porto tocasse para a maré da manhã."),
                                QStringLiteral("\"Fique\", disse ele. \"Por favor, fique.\""), QStringLiteral("Mara contou os postes do cais, de um a nove.")}},
        {QStringLiteral("nl"), {QStringLiteral("Ja."), QStringLiteral("Waar ging de wachter heen toen de lamp uitging?"),
                                QStringLiteral("Op 14 maart 1912 schreef ze 37 brieven."),
                                QStringLiteral("De mist lag op de rivier als een ingehouden adem, en de boten wachtten bij de steiger tot de klok van de haven luidde voor het ochtendtij."),
                                QStringLiteral("\"Blijf\", zei hij. \"Alsjeblieft, blijf.\""), QStringLiteral("Mara telde de palen van de steiger, een tot negen.")}},
        {QStringLiteral("ru"), {QStringLiteral("Да."), QStringLiteral("Куда ушёл смотритель, когда погасла лампа?"),
                                QStringLiteral("Четырнадцатого марта 1912 года она написала 37 писем."),
                                QStringLiteral("Туман лежал на реке, как затаённое дыхание, и лодки ждали у причала, пока колокол гавани не позвал утренний прилив."),
                                QStringLiteral("«Останься», — сказал он. «Пожалуйста, останься»."), QStringLiteral("Мара сосчитала столбы причала, от одного до девяти.")}},
    };
    QStringList l = all.value(lang);
    bool ok = false;
    const int n = qEnvironmentVariableIntValue("QB_V0106C_SENTENCES", &ok);
    if (ok && n > 0)
        l = l.mid(0, n);
    return l;
}

// ---------------------------------------------------------------- one voice

struct VoiceResult {
    int sentences = 0, silent = 0, retakes = 0; // (retakes: sentences made again because the first take had no speech)
    double loudness = -100;
    QStringList silentOnes;
};

static double peakDb(const QVector<float> &pcm)
{
    float peak = 0;
    for (float v : pcm)
        peak = std::max(peak, std::fabs(v));
    return peak > 0 ? 20.0 * std::log10(double(peak)) : -200.0;
}

// (QB_V0106C_DIAG) a sentence without speech: each take as it came, the voice's sound alone (no clip text), and the sentence read
// together with its neighbour against the neighbour alone
static void diagnose(ai::Model &model, const QString &lang, const ai::Voice &voice, const QStringList &all, int index)
{
    const QString text = all[index];
    QString err;
    ai::SynthOptions o;
    o.seed = 3;
    for (int take = 0; take < 3; ++take) {
        if (take > 0)
            o.seed += 7919 * take;
        QVector<float> pcm;
        const bool ok = model.synthesize(text, lang, voice, nullptr, nullptr, &pcm, &err, o);
        readaloud::audio::gain(pcm, voice.gainDb);
        info(QStringLiteral("DIAG    take %1 (seed %2): %3 s long, %4 s of speech, peak %5 dBFS%6").arg(take + 1).arg(o.seed)
                 .arg(pcm.size() / 24000.0, 0, 'f', 2).arg(speechSeconds(pcm, 24000.0), 0, 'f', 2).arg(peakDb(pcm), 0, 'f', 1)
                 .arg(ok ? QString() : QStringLiteral(" (") + err + QLatin1Char(')')));
    }
    ai::Voice bare = voice;
    bare.clipText.clear();
    o.seed = 3;
    QVector<float> pcm;
    model.synthesize(text, lang, bare, nullptr, nullptr, &pcm, &err, o);
    readaloud::audio::gain(pcm, voice.gainDb);
    info(QStringLiteral("DIAG    without the clip's text: %1 s long, %2 s of speech").arg(pcm.size() / 24000.0, 0, 'f', 2).arg(speechSeconds(pcm, 24000.0), 0, 'f', 2));
    const int other = index + 1 < all.size() ? index + 1 : index - 1;
    if (other < 0)
        return;
    const QString joined = other > index ? text + QLatin1Char(' ') + all[other] : all[other] + QLatin1Char(' ') + text;
    QVector<float> both, alone;
    model.synthesize(joined, lang, voice, nullptr, nullptr, &both, &err, o);
    model.synthesize(all[other], lang, voice, nullptr, nullptr, &alone, &err, o);
    readaloud::audio::gain(both, voice.gainDb);
    readaloud::audio::gain(alone, voice.gainDb);
    info(QStringLiteral("DIAG    with its neighbour: %1 s of speech; the neighbour alone: %2 s").arg(speechSeconds(both, 24000.0), 0, 'f', 2).arg(speechSeconds(alone, 24000.0), 0, 'f', 2));
}

static VoiceResult readSentences(ai::Model &model, const QString &lang, const ai::Voice &voice, QString *err)
{
    VoiceResult r;
    QVector<float> all;
    const QStringList texts = sentencesOf(lang);
    const bool diag = qEnvironmentVariableIntValue("QB_V0106C_DIAG") == 1;
    for (int index = 0; index < texts.size(); ++index) {
        const QString &text = texts[index];
        QVector<float> pcm;
        ai::SynthOptions o;
        o.seed = 3;
        // (0.106.2: as Read Aloud makes a sentence, a take without speech made again)
        int takes = 0;
        const bool ok = readaloud::synthesizeSentence(model, text, lang, voice, nullptr, &pcm, err, o, true, &takes);
        r.retakes += takes > 1 ? 1 : 0;
        readaloud::audio::gain(pcm, voice.gainDb); // (as Read Aloud plays it: 0.103.0, item 204)
        readaloud::audio::normalizeLoudness(pcm, 24000); // (and each sentence at -21 LUFS: 0.108.0, item 331)
        ++r.sentences;
        const double speech = ok ? speechSeconds(pcm, 24000.0) : 0;
        // sound: the least the program takes (0.05 s a word, at least 0.1 s)
        const double least = readaloud::leastSpeech(text);
        if (!ok || speech < least) {
            ++r.silent;
            r.silentOnes << QStringLiteral("\"%1\" (%2 s of speech in %3 s%4)").arg(text.left(40)).arg(speech, 0, 'f', 2).arg(pcm.size() / 24000.0, 0, 'f', 2)
                                .arg(ok ? QString() : QStringLiteral(", ") + *err);
            if (diag) {
                info(QStringLiteral("DIAG  \"%1\"").arg(text.left(60)));
                diagnose(model, lang, voice, texts, index);
            }
        }
        all += pcm;
        all += QVector<float>(int(0.3 * 24000), 0.0f); // (a pause between the sentences, as the reading has)
    }
    r.loudness = lufs(all, 24000.0);
    return r;
}

static int g_voicesRead = 0; // (rc8: the voices that read, so that a run that read none cannot pass)

static void report(const QString &what, const VoiceResult &r)
{
    ++g_voicesRead;
    check(r.silent == 0, QStringLiteral("221: %1: each of its %2 sentences gives sound%3").arg(what).arg(r.sentences)
                             .arg(r.retakes ? QStringLiteral(" (%1 made again)").arg(r.retakes) : QString()),
          r.silentOnes.join(QStringLiteral("; ")));
    // (Windows 0.106.0: on Windows some Qwen3-TTS voices read 2 to 3 dB louder, and not the same from run to run; since 0.108.0,
    // item 331, each sentence is brought to -21 LUFS while it is read, so 2 LU on every system again)
    const double band = 2.0;
    check(r.loudness > -21.0 - band && r.loudness < -21.0 + band,
          QStringLiteral("275: %1: %2 LUFS (204's -21 LUFS, within %3 LU)").arg(what).arg(r.loudness, 0, 'f', 1).arg(band, 0, 'f', 0));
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
    // the program's own catalog (the real voices' names and gains): this test program has not the program's resources, so the file
    // itself (rc8: without it the catalog was empty and every model was passed over without a word)
    qputenv("QB_AI_CATALOG", QB_TEST_SOURCE_DIR "/resources/ai/models.json");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0106cTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0106cTest"));
    QGuiApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());

    // (Windows 0.106.0: the measure itself, with no model, on every system; without it the suite had no check outside the real-model
    // run, and Windows' runner counts a suite without checks as failed) ITU-R BS.1770's constant -0.691 cancels the K-weighting's
    // gain at 997 Hz: a sine of that frequency reads its RMS level, -23.0 LUFS for a peak of 0.1 (RMS -23.01 dBFS)
    {
        auto sine = [](double peak) {
            QVector<float> v(3 * 24000);
            for (int i = 0; i < v.size(); ++i)
                v[i] = float(peak * std::sin(2 * M_PI * 997.0 * i / 24000.0));
            return v;
        };
        const double a = lufs(sine(0.1), 24000.0), b = lufs(sine(0.05), 24000.0);
        check(std::abs(a + 23.0) < 0.15, QStringLiteral("the loudness measure: a 997 Hz sine of peak 0.1 reads -23.0 LUFS (BS.1770)"),
              QString::number(a, 'f', 3));
        check(std::abs((a - b) - 6.02) < 0.05, QStringLiteral("... and half its level 6.02 LU less"), QString::number(a - b, 'f', 3));
        check(lufs(QVector<float>(3 * 24000, 0.0f), 24000.0) == -100, QStringLiteral("... and silence has no loudness (below the gate)"));
        // 0.108.0 (item 331): the program's own measure agrees with this one, and each sentence is brought to -21 LUFS, by at
        // most 6 dB either way; what cannot be measured (shorter than a block, silence) stays as it is
        check(std::abs(readaloud::audio::integratedLoudness(sine(0.1), 24000) - a) < 0.01,
              QStringLiteral("331: the program's loudness measure reads what this one reads"));
        QVector<float> soft = sine(0.08), loud = sine(0.2), quiet = sine(0.01), shortOne = sine(0.05).mid(0, 24000 / 5),
                       veryLoud = sine(0.6);
        const double gs = readaloud::audio::normalizeLoudness(soft, 24000), gl = readaloud::audio::normalizeLoudness(loud, 24000),
                     gq = readaloud::audio::normalizeLoudness(quiet, 24000), gv = readaloud::audio::normalizeLoudness(veryLoud, 24000);
        const QVector<float> shortBefore = shortOne;
        const double g0 = readaloud::audio::normalizeLoudness(shortOne, 24000);
        check(std::abs(lufs(soft, 24000.0) + 21.0) < 0.2 && gs > 0, QStringLiteral("331: a sentence 4 LU too quiet is brought up to -21 LUFS"),
              QString::number(lufs(soft, 24000.0), 'f', 2) + QStringLiteral(" after +") + QString::number(gs, 'f', 2));
        check(std::abs(lufs(loud, 24000.0) + 21.0) < 0.3 && gl < 0, QStringLiteral("331: a sentence 4 LU too loud is brought down to -21 LUFS"),
              QString::number(lufs(loud, 24000.0), 'f', 2));
        check(std::abs(gv + 6.0) < 0.01, QStringLiteral("331: a very loud sentence loses 6 dB at most"), QString::number(gv, 'f', 2));
        check(std::abs(gq - 6.0) < 0.01 && std::abs(lufs(quiet, 24000.0) - (lufs(sine(0.01), 24000.0) + 6.0)) < 0.2,
              QStringLiteral("331: a very quiet sentence gets 6 dB at most"), QString::number(gq, 'f', 2));
        check(g0 == 0 && shortOne == shortBefore, QStringLiteral("331: a piece shorter than one block of the measure stays as it is"));
    }
    const QString dir = qEnvironmentVariable("QB_V0106C_REAL_DIR"), smallLib = qEnvironmentVariable("QB_V0106C_REAL_LIB");
    const QString qbai = QStringLiteral(QB_TEST_BUILD_DIR) + QStringLiteral("/qbai/" QB_TEST_QBAI "");
    if (dir.isEmpty() || !QFileInfo(dir).isDir()) {
        info(QStringLiteral("SKIP  (the real voices) QB_V0106C_REAL_DIR is not set (tools/real-model-checks.sh sets it)"));
        std::printf("%d failure(s)\n", failures);
        return failures ? 1 : 0;
    }
    const QStringList only = qEnvironmentVariable("QB_V0106C_ONLY").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const QStringList voices = qEnvironmentVariable("QB_V0106C_VOICES").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const ai::Catalog &cat = ai::Catalog::builtIn();
    check(cat.models.size() > 10, QStringLiteral("(the program's catalog is read: %1 models)").arg(cat.models.size()));
    modelmem::ModelMemory mm;
    QString err;

    // the voice and style packs of every language, where Read Aloud keeps them
    for (const QString &l : {QStringLiteral("en"), QStringLiteral("de"), QStringLiteral("es"), QStringLiteral("fr"), QStringLiteral("pt"), QStringLiteral("it"), QStringLiteral("ru")}) {
        for (const auto &pack : {qMakePair(QStringLiteral("read-aloud-voices-%1.zip").arg(l), voicesDir(l)), qMakePair(QStringLiteral("read-aloud-styles-%1.zip").arg(l), stylesDir(l))}) {
            const QString zip = dir + QStringLiteral("/packs/") + pack.first;
            if (!QFileInfo::exists(zip))
                continue;
            QDir().mkpath(pack.second);
            QProcess::execute(QStringLiteral("python3"), {QStringLiteral("-I"), QStringLiteral("-c"),
                                                          QStringLiteral("import sys, zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])"), zip, pack.second});
        }
    }

    // ---- the small voices (Pocket TTS, Phonon)
    if (smallLib.isEmpty() || !QFileInfo::exists(smallLib)) {
        info(QStringLiteral("SKIP  (the small voices) QB_V0106C_REAL_LIB (libqbvoice) is not there"));
    } else {
        qputenv("QB_VOICE_ENGINE_LIB", smallLib.toUtf8());
        const bool loaded = ai::VoiceEngine::instance().ensureLoaded(&err); // (first: the version is there only after the load)
        check(loaded, QStringLiteral("(the small voices' engine loads: %1)").arg(ai::VoiceEngine::instance().version()), err);
        for (const ai::CatalogModel &m : cat.models) {
            if (!isSmallVoice(&m) || (!only.isEmpty() && !only.contains(m.id)))
                continue;
            if (!QFileInfo::exists(dir + QLatin1Char('/') + m.id + QLatin1Char('/') + m.model)) {
                info(QStringLiteral("SKIP  %1: not downloaded").arg(m.id));
                continue;
            }
            const QString lang = m.languages.value(0);
            ai::Model model(QStringLiteral("read-aloud:v0106c-") + m.id, &mm);
            ai::ModelFiles f;
            f.kind = m.engineKind();
            f.model = dir + QLatin1Char('/') + m.id + QLatin1Char('/') + m.model;
            f.language = lang;
            f.name = m.id;
            f.memoryBytes = qint64(m.memoryMB) << 20;
            if (!model.load(f, QStringLiteral("cpu"), &err)) {
                check(false, QStringLiteral("%1 loads").arg(m.id), err);
                continue;
            }
            for (const QString &v : voiceIds()) {
                ai::Voice voice;
                if (!makeVoice(m, lang, v, QStringLiteral("neutral"), &voice, &err)) {
                    check(false, QStringLiteral("(%1 %2: the voice is made)").arg(m.id, v), err);
                    continue;
                }
                QElapsedTimer t;
                t.start();
                const VoiceResult r = readSentences(model, lang, voice, &err);
                info(QStringLiteral("      %1 %2 (%3): %4 LUFS, gain %5 dB, %6 s").arg(m.id, v, voice.preset).arg(r.loudness, 0, 'f', 1).arg(voice.gainDb, 0, 'f', 1).arg(t.elapsed() / 1000.0, 0, 'f', 1));
                report(QStringLiteral("%1 %2").arg(m.id, v), r);
            }
            model.unload();
        }
    }

    // ---- Qwen3-TTS 1.7B and 0.6B, every voice of every language (the style pack's neutral clip, or the voice pack's)
    if (!QFileInfo::exists(qbai)) {
        info(QStringLiteral("SKIP  (Qwen3-TTS) the AI engine %1 is not built").arg(qbai));
    } else {
        qputenv("QB_AI_ENGINE_LIB", qbai.toUtf8());
        ai::Engine::instance().unloadForTests();
        check(ai::Engine::instance().ensureLoaded(&err), QStringLiteral("(the AI engine loads)"), err);
        for (const auto &spec : {qMakePair(QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("qwen")), qMakePair(QStringLiteral("qwen3-tts-0.6b-q8"), QStringLiteral("qwen06"))}) {
            const ai::CatalogModel *m = cat.model(spec.first);
            if (!m || (!only.isEmpty() && !only.contains(m->id)))
                continue;
            const QString talker = dir + QLatin1Char('/') + spec.second + QLatin1Char('/') + m->model, tok = dir + QLatin1Char('/') + spec.second + QLatin1Char('/') + m->extra;
            if (!QFileInfo::exists(talker) || !QFileInfo::exists(tok)) {
                info(QStringLiteral("SKIP  %1: not downloaded").arg(m->id));
                continue;
            }
            ai::Model model(QStringLiteral("read-aloud:v0106c-") + m->id, &mm);
            ai::ModelFiles f;
            f.kind = QBAI_TTS_QWEN;
            f.model = talker;
            f.extra = tok;
            f.name = m->title;
            if (!model.load(f, QStringLiteral("cpu"), &err)) {
                check(false, QStringLiteral("%1 loads").arg(m->id), err);
                continue;
            }
            for (const QString &lang : m->languages) {
                if (!voicePackInstalled(lang) && !stylePackInstalled(lang)) {
                    info(QStringLiteral("SKIP  %1 %2: no voice pack").arg(m->id, lang));
                    continue;
                }
                for (const QString &v : voiceIds()) {
                    if (!voices.isEmpty() && !voices.contains(lang + QLatin1Char(':') + v))
                        continue;
                    ai::Voice voice;
                    if (!makeVoice(*m, lang, v, QStringLiteral("neutral"), &voice, &err)) {
                        check(false, QStringLiteral("(%1 %2 %3: the voice is made)").arg(m->id, lang, v), err);
                        continue;
                    }
                    QElapsedTimer t;
                    t.start();
                    const VoiceResult r = readSentences(model, lang, voice, &err);
                    info(QStringLiteral("      %1 %2 %3: %4 LUFS, gain %5 dB, %6 s").arg(m->id, lang, v).arg(r.loudness, 0, 'f', 1).arg(voice.gainDb, 0, 'f', 1).arg(t.elapsed() / 1000.0, 0, 'f', 1));
                    report(QStringLiteral("%1 %2 %3").arg(m->id, lang, v), r);
                }
            }
            model.unload();
        }
    }
    check(g_voicesRead > 0, QStringLiteral("(voices read in this run: %1)").arg(g_voicesRead));
    std::printf("%d failure(s)\n", failures);
    return failures;
}
