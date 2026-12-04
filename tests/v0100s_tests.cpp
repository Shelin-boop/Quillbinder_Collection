// Audit fixes of the Kokoro engine (0.100.0, KOKORO-1 to 3, 6 and 7): a damaged or hostile voices file is refused with a reason and never
// ends the program (the reader checks the shape by hand, the number of entries, the size and that no two entries share their data), a model
// whose audio output is not float32 is refused and the output is found by its name, Automatic keeps Qwen3-TTS when the Kokoro engine
// package is not usable, a failed Kokoro load falls back to Qwen3-TTS, the reason of a switch is "memory" only for a refusal by the memory
// rule, and when both loads fail both reasons are told. The voices reader is compiled into the test (no library needed); the model
// checks need <build>/qbkokoro/libqbkokoro.so.1, ONNX Runtime (<build>/onnxruntime) and espeak-ng's data and print a SKIP line without.
//
//   xvfb-run -a ./qb_v0100s_tests /tmp/shots
#include "engine_names.h"
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/KokoroEngine.h"
#include "core/ModelMemory.h"
#include "core/Pronunciation.h"
#include "core/ReadAloud.h"
#include "core/Zip.h"
#include "npz.h"

#include <QCoreApplication>
#include <QDir>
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
#include <cstring>

using namespace qb;
using namespace qb::readaloud;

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

static QByteArray wavFile(int rate, int samples)
{
    QByteArray d;
    auto le = [&](quint32 v, int n) { for (int i = 0; i < n; ++i) d.append(char((v >> (8 * i)) & 0xff)); };
    d += "RIFF"; le(36 + samples * 2, 4); d += "WAVEfmt "; le(16, 4); le(1, 2); le(1, 2); le(rate, 4); le(rate * 2, 4); le(2, 2); le(16, 2);
    d += "data"; le(samples * 2, 4);
    for (int i = 0; i < samples; ++i) le(quint16(qint16(3000 * ((i / 20) % 2 ? 1 : -1))), 2);
    return d;
}

// ---- a voices file the engine reads: a NumPy .npz (stored zip) with one array of 510 x 1 x 256 floats per voice; row r holds r * 1e-4
static QByteArray npyOf(const QByteArray &rows)
{
    QByteArray header = "{'descr': '<f4', 'fortran_order': False, 'shape': (510, 1, 256), }";
    while ((10 + header.size() + 1) % 64 != 0)
        header += ' ';
    header += '\n';
    QByteArray out("\x93NUMPY\x01\x00", 8);
    out.append(char(header.size() & 0xff)).append(char(header.size() >> 8));
    return out + header + rows;
}
static QByteArray styleRows()
{
    QByteArray rows(510 * 256 * 4, '\0');
    for (int r = 0; r < 510; ++r)
        for (int k = 0; k < 256; ++k) {
            const float v = float(r) * 1e-4f;
            std::memcpy(rows.data() + (r * 256 + k) * 4, &v, 4);
        }
    return rows;
}
static bool writeNpz(const QString &path, const QStringList &voices, bool compress = false)
{
    ZipWriter z(path);
    const QByteArray npy = npyOf(styleRows());
    for (const QString &v : voices)
        if (!z.addFile(v + QStringLiteral(".npy"), npy, compress))
            return false;
    return z.close();
}

// the entries of the checks' catalog
static QJsonObject fileEntry(const QString &name, qint64 size)
{
    return QJsonObject{{"name", name}, {"asset", name}, {"size", size}, {"sha256", QString(64, QLatin1Char('0'))}};
}
static QJsonObject kokoroEntry(const QString &id, const QString &language, const QStringList &voices, const QString &onnx, qint64 onnxSize, const QString &npz, qint64 npzSize)
{
    return QJsonObject{{"id", id}, {"title", id}, {"kinds", QJsonArray{"tts"}}, {"engine", "kokoro"}, {"languages", QJsonArray{language}},
                       {"voices", QJsonArray::fromStringList(voices)}, {"memoryMB", 50}, {"sizeMB", 1}, {"model", onnx}, {"extra", npz}, {"license", "Apache-2.0"},
                       {"release", "models-7"}, {"files", QJsonArray{fileEntry(onnx, onnxSize), fileEntry(npz, npzSize)}}};
}
static void installFiles(const QString &id, const QString &onnxName, const QString &onnxFrom, const QString &npzName, const QString &npzFrom)
{
    QDir().mkpath(ai::modelDir(id));
    QFile::remove(ai::modelDir(id) + QLatin1Char('/') + onnxName);
    QFile::remove(ai::modelDir(id) + QLatin1Char('/') + npzName);
    QFile::copy(onnxFrom, ai::modelDir(id) + QLatin1Char('/') + onnxName);
    QFile::copy(npzFrom, ai::modelDir(id) + QLatin1Char('/') + npzName);
    writeFile(ai::modelDir(id) + QStringLiteral("/.checked"), "ok");
}

struct Run {
    bool ok = false;
    QString error;
    QStringList spoken;
};

static Run readText(Session &session, const QString &text, const Settings &s, int timeoutMs = 30000)
{
    Run r;
    QSignalSpy fin(&session, &Session::finished), failed(&session, &Session::failed);
    r.ok = session.start(text, 0, s, &r.error);
    if (!r.ok)
        return r;
    const bool done = waitFor([&] { return !fin.isEmpty() || !failed.isEmpty(); }, timeoutMs);
    r.ok = done && failed.isEmpty() && fin.value(0).value(0).toBool();
    if (!failed.isEmpty())
        r.error = failed.value(0).value(0).toString();
    r.spoken = session.spokenTexts();
    return r;
}


static QString g_source, g_build, g_work, g_fakeLib, g_kokoroLib, g_data, g_ort;

// ======================================================================================================== the voices reader (KOKORO-1, KOKORO-2)

static void put16(QByteArray &d, quint32 v) { d.append(char(v & 0xff)).append(char((v >> 8) & 0xff)); }
static void put32(QByteArray &d, quint32 v) { put16(d, v & 0xffff); put16(d, v >> 16); }

// a stored zip by hand: `names` are the files (one array each); `repeatLast` more directory entries that point to the last local header
static QByteArray zipOf(const QStringList &names, const QByteArray &npy, int repeatLast = 0)
{
    QByteArray out, dir;
    QList<quint32> offsets;
    for (const QString &n : names) {
        offsets << quint32(out.size());
        const QByteArray nm = n.toUtf8() + ".npy";
        put32(out, 0x04034B50); put16(out, 20); put16(out, 0); put16(out, 0); put16(out, 0); put16(out, 0); put32(out, 0);
        put32(out, quint32(npy.size())); put32(out, quint32(npy.size())); put16(out, quint32(nm.size())); put16(out, 0);
        out += nm + npy;
    }
    int entries = 0;
    auto central = [&](const QString &n, quint32 off) {
        const QByteArray nm = n.toUtf8() + ".npy";
        put32(dir, 0x02014B50); put16(dir, 20); put16(dir, 20); put16(dir, 0); put16(dir, 0); put16(dir, 0); put16(dir, 0); put32(dir, 0);
        put32(dir, quint32(npy.size())); put32(dir, quint32(npy.size())); put16(dir, quint32(nm.size())); put16(dir, 0); put16(dir, 0);
        put16(dir, 0); put16(dir, 0); put32(dir, 0); put32(dir, off);
        dir += nm;
        ++entries;
    };
    for (int i = 0; i < names.size(); ++i)
        central(names[i], offsets[i]);
    for (int i = 0; i < repeatLast; ++i)
        central(QStringLiteral("copy%1").arg(i), offsets.last());
    const quint32 dirAt = quint32(out.size());
    out += dir;
    put32(out, 0x06054B50); put16(out, 0); put16(out, 0); put16(out, quint32(entries)); put16(out, quint32(entries));
    put32(out, quint32(dir.size())); put32(out, dirAt); put16(out, 0);
    return out;
}

static QByteArray npyShape(const QByteArray &shape, const QByteArray &rows)
{
    QByteArray header = "{'descr': '<f4', 'fortran_order': False, 'shape': " + shape + ", }";
    while ((10 + header.size() + 1) % 64 != 0)
        header += ' ';
    header += '\n';
    QByteArray out("\x93NUMPY\x01\x00", 8);
    out.append(char(header.size() & 0xff)).append(char(header.size() >> 8));
    return out + header + rows;
}

static void readerTests()
{
    std::printf("== the voices reader: a damaged or hostile file is refused with a reason (it never throws)\n");
    auto readBytes = [&](const QByteArray &b, QString *why) {
        std::vector<qbkokoro::Voice> v;
        std::string err;
        const bool ok = qbkokoro::readVoicesFromMemory(std::string(b.constData(), size_t(b.size())), &v, &err);
        if (why)
            *why = QString::fromStdString(err);
        return ok ? int(v.size()) : -1;
    };
    QString why;
    const QByteArray rows(2 * 256 * 4, '\0');
    const QByteArray good = npyShape("(2, 1, 256)", rows);
    check(readBytes(zipOf({QStringLiteral("a"), QStringLiteral("b")}, good), &why) == 2, QStringLiteral("(a good file of two voices is read)"), why);
    for (const char *shape : {"(x5, 256)", "(-1, 256)", "(99999999999999999999, 256)", "(1e3, 256)", "(5.5, 256)", "(0x10, 256)"}) {
        const int n = readBytes(zipOf({QStringLiteral("a")}, npyShape(shape, rows)), &why);
        check(n < 0 && !why.isEmpty(), QStringLiteral("shape %1 is refused with a reason (it threw before)").arg(QString::fromLatin1(shape)), why);
    }
    // each size is small but the product wraps count * 4 in 64 bits
    check(readBytes(zipOf({QStringLiteral("a")}, npyShape("(1048576, 1048576, 1048576, 1048576)", rows)), &why) < 0 && !why.isEmpty(), QStringLiteral("a shape whose product overflows is refused"), why);
    check(readBytes(zipOf({QStringLiteral("a")}, npyShape("(4294967296, 4294967296)", rows)), &why) < 0, QStringLiteral("sizes above 2^20 are refused"), why);
    check(readBytes(zipOf({QStringLiteral("a")}, npyShape("(1048576, 256)", rows)), &why) < 0 && why.contains(QLatin1String("large")), QStringLiteral("a shape larger than the limit is refused before it is allocated"), why);
    // the same data many times
    check(readBytes(zipOf({QStringLiteral("a")}, good, 60000), &why) < 0 && why.contains(QLatin1String("too many")), QStringLiteral("65,000 directory entries are refused as too many"), why);
    check(readBytes(zipOf({QStringLiteral("a")}, good, 200), &why) < 0 && why.contains(QLatin1String("shares")), QStringLiteral("entries that all point to one array are refused (the data is read once)"), why);
    {
        QStringList names;
        for (int i = 0; i < 54; ++i)
            names << QStringLiteral("voice%1").arg(i);
        check(readBytes(zipOf(names, good), &why) == 54, QStringLiteral("(54 voices, as the real English file, are read)"), why);
    }
    // a file above the size limit is refused without reading it
    {
        const QString big = g_work + QStringLiteral("/big.npz");
        QFile f(big);
        if (!f.open(QIODevice::WriteOnly))
            return;
        f.resize(qint64(65) * 1024 * 1024);
        f.close();
        std::vector<qbkokoro::Voice> v;
        std::string err;
        check(!qbkokoro::readVoices(big.toStdString(), &v, &err) && err.find("larger") != std::string::npos, QStringLiteral("a voices file above 64 MB is refused"), QString::fromStdString(err));
        QFile::remove(big);
        const QString good2 = g_work + QStringLiteral("/good.npz");
        writeFile(good2, zipOf({QStringLiteral("a"), QStringLiteral("b")}, good));
        check(qbkokoro::readVoices(good2.toStdString(), &v, &err) && v.size() == 2 && v[0].count() == 2, QStringLiteral("a voices file is read once from the disk"), QString::fromStdString(err));
    }
}

// ======================================================================================================== the model (KOKORO-1, KOKORO-3)

static void modelTests(const QString &voicesOk)
{
    std::printf("== libqbkokoro: the output must be float32 and is found by its name; a hostile voices file does not end the program\n");
    if (g_kokoroLib.isEmpty() || g_data.isEmpty() || g_ort.isEmpty()) {
        info(QStringLiteral("SKIP  (model) libqbkokoro, ONNX Runtime (<build>/onnxruntime) or espeak-ng's data is not there"));
        return;
    }
    modelmem::ModelMemory mm;
    auto load = [&](const QString &onnx, const QString &voices, QString *err, QString *voiceList = nullptr) {
        ai::Model model(QStringLiteral("read-aloud:v0100s"), &mm);
        ai::ModelFiles f;
        f.kind = QBAI_TTS_KOKORO;
        f.model = onnx;
        f.extra = voices;
        f.name = QStringLiteral("test");
        f.memoryBytes = qint64(50) * 1024 * 1024;
        const bool ok = model.load(f, QStringLiteral("cpu"), err);
        if (ok && voiceList) {
            QVector<float> pcm;
            ai::Voice v;
            v.preset = QStringLiteral("af_heart");
            const bool made = model.synthesize(QStringLiteral("Hello world."), QStringLiteral("en"), v, nullptr, nullptr, &pcm, err, ai::SynthOptions());
            *voiceList = made ? QString::number(pcm.size()) : QString();
        }
        model.unload();
        return ok;
    };
    QString err, samples;
    check(load(g_source + QStringLiteral("/tests/data/fake-kokoro.onnx"), voicesOk, &err, &samples) && samples.toInt() > 2, QStringLiteral("(the stand-in model with a float32 output reads)"), err);
    err.clear();
    check(!load(g_source + QStringLiteral("/tests/data/fake-kokoro-f16.onnx"), voicesOk, &err) && err.contains(QLatin1String("float32")),
          QStringLiteral("KOKORO-3: a model whose audio output is float16 is refused at load with a reason (it was read as float32: a heap over-read)"), err);
    err.clear();
    samples.clear();
    check(load(g_source + QStringLiteral("/tests/data/fake-kokoro-first-duration.onnx"), voicesOk, &err, &samples) && samples.toInt() > 2,
          QStringLiteral("KOKORO-3: with the first output called duration, the waveform is found by its name and read"), err);
    // a hostile voices file: refused with a reason, the program goes on
    const QByteArray rows(2 * 256 * 4, '\0');
    int n = 0;
    for (const char *shape : {"(x5, 256)", "(-1, 256)", "(99999999999999999999, 256)", "(4294967296, 4294967296, 4294967296)"}) {
        const QString bad = g_work + QStringLiteral("/hostile%1.npz").arg(n++);
        writeFile(bad, zipOf({QStringLiteral("af_heart")}, npyShape(shape, rows)));
        err.clear();
        check(!load(g_source + QStringLiteral("/tests/data/fake-kokoro.onnx"), bad, &err) && !err.isEmpty(),
              QStringLiteral("KOKORO-1: a voices file with the shape %1 is refused by the engine (the exception ended the program before)").arg(QString::fromLatin1(shape)), err);
    }
}

// ======================================================================================================== the choice and the fallbacks (KOKORO-6, KOKORO-7)

static void installModel(const QString &mid, const QString &onnxFrom = QString(), const QString &voicesFrom = QString())
{
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(mid);
    if (!m)
        return;
    QDir(ai::modelDir(mid)).removeRecursively();
    QDir().mkpath(ai::modelDir(mid));
    for (const ai::CatalogFile &f : m->files) {
        const QString to = ai::modelDir(mid) + QLatin1Char('/') + f.name;
        if (!onnxFrom.isEmpty() && f.name == m->model)
            QFile::copy(onnxFrom, to);
        else if (!voicesFrom.isEmpty() && f.name == m->extra)
            QFile::copy(voicesFrom, to);
        else
            writeFile(to, QByteArray(int(f.size), 'x'));
    }
    writeFile(ai::modelDir(mid) + QStringLiteral("/.checked"), "ok");
}

static void sessionTests(const QString &fakeOnnx, const QString &voicesOk)
{
    std::printf("== Automatic keeps Qwen3-TTS when the Kokoro engine is not usable; a failed load falls back; the reasons\n");
    const ai::CatalogModel *qwen = ai::Catalog::builtIn().model(modelId());
    if (!qwen) {
        check(false, QStringLiteral("(the checks' catalog has Qwen3-TTS)"));
        return;
    }
    modelmem::ModelMemory &mm = modelmem::ModelMemory::instance();
    QList<ai::Device> none;
    Settings s;
    s.language = QStringLiteral("en");
    s.device = QStringLiteral("cpu");
    s.sentencePauseMs = 0;
    s.paragraphPauseMs = 0;
    s.engine = QStringLiteral("auto");
    installModel(modelId());
    installModel(QStringLiteral("kokoro-en"), fakeOnnx, voicesOk);
    rememberSpeed(modelId(), s.device, 1.4);   // Qwen3-TTS is slower than real time here: Automatic wants Kokoro
    {
        const QByteArray had = qgetenv("QB_KOKORO_ENGINE_LIB");
        const bool engineThere = !g_kokoroLib.isEmpty() && !g_data.isEmpty() && !g_ort.isEmpty();
        if (engineThere) {
            const EngineChoice c = chooseEngine(s, none, true);
            check(c.model && c.kokoro && c.reason == QLatin1String("slow"), QStringLiteral("(with the Kokoro engine in place, a slow Qwen3-TTS: Kokoro reads)"), c.reason);
        }
        qputenv("QB_KOKORO_ENGINE_LIB", QByteArray("/nonexistent/" QB_TEST_QBKOKORO ""));   // the package removed, switched off or built for other libraries
        const EngineChoice c = chooseEngine(s, none, true);
        check(c.model && !c.kokoro && c.model->id == modelId(), QStringLiteral("KOKORO-6: Kokoro's voice is installed but its engine package is not usable: Automatic keeps Qwen3-TTS (slow) and does not fail"), c.reason);
        const EngineChoice p = chooseEngine(s, none, false);
        check(p.model != nullptr, QStringLiteral("... the page's choice (not only installed) is not changed"));
        // only Kokoro's voice installed and no engine: nothing can read; no model, not a failing Kokoro
        installModel(modelId());
        QDir(ai::modelDir(modelId())).removeRecursively();
        const EngineChoice only = chooseEngine(s, none, true);
        check(!only.model, QStringLiteral("... Qwen3-TTS not installed and Kokoro's engine missing: no model (the page says so before Play)"), only.reason);
        installModel(modelId());
        if (had.isEmpty())
            qunsetenv("QB_KOKORO_ENGINE_LIB");
        else
            qputenv("QB_KOKORO_ENGINE_LIB", had);
    }
    if (g_kokoroLib.isEmpty() || g_data.isEmpty() || g_ort.isEmpty()) {
        info(QStringLiteral("SKIP  (session) libqbkokoro, ONNX Runtime or espeak-ng's data is not there"));
        return;
    }
    // the memory rule's refusal and another failure are told apart (KOKORO-7)
    {
        writeFile(ai::modelDir(modelId()) + QStringLiteral("/talker.gguf"), QByteArray("FAIL").leftJustified(2000, 'm'));
        ai::Model m(QStringLiteral("read-aloud:v0100s-q"), &mm);
        ai::ModelFiles f = ai::modelFiles(*qwen);
        QString err;
        check(!m.load(f, QStringLiteral("cpu"), &err) && !m.lastLoadRefused(), QStringLiteral("KOKORO-7: a load that fails inside the engine is not a refusal by the memory rule"), err);
        f.memoryBytes = qint64(1) << 60;
        writeFile(ai::modelDir(modelId()) + QStringLiteral("/talker.gguf"), QByteArray(2000, 'm'));
        check(!m.load(f, QStringLiteral("cpu"), &err) && m.lastLoadRefused(), QStringLiteral("KOKORO-7: a load the memory rule refuses is told so (lastLoadRefused)"), err);
    }
    Session session;
    writeFile(voicesDir(QStringLiteral("en")) + QStringLiteral("/female1-neutral.wav"), wavFile(24000, 300));
    writeFile(voicesDir(QStringLiteral("en")) + QStringLiteral("/female1-neutral.txt"), "Voice pack text neutral");
    // Kokoro's voices file is damaged: Automatic picks Kokoro (slow Qwen3-TTS), the load fails, Qwen3-TTS reads instead
    {
        writeFile(g_work + QStringLiteral("/damaged.npz"), "not a zip file at all");
        installModel(QStringLiteral("kokoro-en"), fakeOnnx, g_work + QStringLiteral("/damaged.npz"));
        QFile::resize(ai::modelDir(QStringLiteral("kokoro-en")) + QStringLiteral("/voices.npz"), QFileInfo(voicesOk).size());
        installModel(modelId());
        writeFile(ai::modelDir(modelId()) + QStringLiteral("/talker.gguf"), QByteArray(2000, 'm'));
        writeFile(ai::modelDir(modelId()) + QStringLiteral("/tok.gguf"), QByteArray(500, 't'));
        mm.reset();
        Session::forgetModels();
        QSignalSpy changed(&session, &Session::engineChanged);
        Run r = readText(session, QStringLiteral("One short sentence."), s);
        check(r.ok && session.usedModelId() == modelId() && session.engineReason() == QLatin1String("load") && changed.size() == 1,
              QStringLiteral("KOKORO-6: Kokoro's load fails (a damaged voices file): Qwen3-TTS reads the same reading, the reason is load"), r.error + QLatin1Char(' ') + session.engineReason());
    }
    // Qwen3-TTS fails to load for another reason than the memory rule: the reason is load, not memory (KOKORO-7)
    {
        installModel(QStringLiteral("kokoro-en"), fakeOnnx, voicesOk);
        writeFile(ai::modelDir(modelId()) + QStringLiteral("/talker.gguf"), QByteArray("FAIL").leftJustified(2000, 'm'));
        mm.reset();
        Session::forgetModels();
        rememberSpeed(modelId(), s.device, 0.0);
        QSignalSpy changed(&session, &Session::engineChanged);
        Run r = readText(session, QStringLiteral("One short sentence."), s);
        check(r.ok && session.usedModelId() == QLatin1String("kokoro-en") && session.engineReason() == QLatin1String("load") && changed.size() == 1,
              QStringLiteral("KOKORO-7: Qwen3-TTS's model file is damaged (not the memory rule): Kokoro reads and the reason is load, not memory"), r.error + QLatin1Char(' ') + session.engineReason());
    }
    // both fail: both reasons are told
    {
        installModel(QStringLiteral("kokoro-en"), fakeOnnx, g_work + QStringLiteral("/damaged.npz"));
        QFile::resize(ai::modelDir(QStringLiteral("kokoro-en")) + QStringLiteral("/voices.npz"), QFileInfo(voicesOk).size());
        mm.reset();
        Session::forgetModels();
        Run r = readText(session, QStringLiteral("One short sentence."), s);
        check(!r.ok && r.error.contains(QLatin1String("Kokoro")) && r.error.contains(QLatin1String("not a zip")) && r.error.size() > 40,
              QStringLiteral("KOKORO-7: when both loads fail the error names Kokoro's reason too (the voices file is no zip), not only Qwen3-TTS's"), r.error);
    }
}

// ======================================================================================================== main

static QString firstExisting(const QStringList &paths, bool dir = false)
{
    for (const QString &p : paths)
        if (!p.isEmpty() && (dir ? QFileInfo(p).isDir() : QFileInfo::exists(p)))
            return QFileInfo(p).absoluteFilePath();
    return QString();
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
    g_source = QStringLiteral(QB_TEST_SOURCE_DIR);
    g_build = QStringLiteral(QB_TEST_BUILD_DIR);
    g_work = home.path() + QStringLiteral("/work");
    QDir().mkpath(g_work);
    g_kokoroLib = firstExisting({g_build + QStringLiteral("/qbkokoro/" QB_TEST_QBKOKORO "")});
    g_data = firstExisting({g_build + QStringLiteral("/espeak-ng/data-min"), QStringLiteral("/usr/lib/x86_64-linux-gnu/espeak-ng-data"), QStringLiteral("/usr/share/espeak-ng-data")}, true);
    g_ort = firstExisting({g_build + QStringLiteral("/onnxruntime/lib/" QB_TEST_ORT "")});
    g_fakeLib = g_build + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI "");
    if (!g_kokoroLib.isEmpty())
        qputenv("QB_KOKORO_ENGINE_LIB", g_kokoroLib.toUtf8());
    if (!g_data.isEmpty())
        qputenv("QB_KOKORO_ESPEAK_DATA", g_data.toUtf8());
    if (!g_ort.isEmpty())
        qputenv("QB_KOKORO_ORT_LIB", g_ort.toUtf8());
    qputenv("QB_AI_ENGINE_LIB", g_fakeLib.toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100sTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100sTest"));
    QGuiApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    Config::forceAndroid(0);
    const QString fakeOnnx = g_source + QStringLiteral("/tests/data/fake-kokoro.onnx");
    const QString voicesOk = g_work + QStringLiteral("/voices-ok.npz");
    writeNpz(voicesOk, {QStringLiteral("af_heart"), QStringLiteral("am_michael")});
    const QString catalogFile = g_work + QStringLiteral("/catalog.json");
    qputenv("QB_AI_CATALOG", catalogFile.toUtf8());
    {
        QJsonArray langs{"en", "de", "es", "fr", "pt", "it", "ru"};
        const QJsonObject qwenEntry{{"id", "qwen3-tts-1.7b-q8"}, {"title", "Qwen3-TTS 1.7B (8-bit)"}, {"kinds", QJsonArray{"tts"}}, {"engine", "qwen3-tts"}, {"languages", langs},
                                    {"memoryMB", 80}, {"sizeMB", 2}, {"model", "talker.gguf"}, {"extra", "tok.gguf"}, {"license", "Apache-2.0"},
                                    {"files", QJsonArray{fileEntry(QStringLiteral("talker.gguf"), 2000), fileEntry(QStringLiteral("tok.gguf"), 500)}}};
        const QJsonArray models{qwenEntry,
            kokoroEntry(QStringLiteral("kokoro-en"), QStringLiteral("en"), {QStringLiteral("af_heart"), QStringLiteral("am_michael")}, QStringLiteral("kokoro.onnx"), QFileInfo(fakeOnnx).size(), QStringLiteral("voices.npz"), QFileInfo(voicesOk).size())};
        writeFile(catalogFile, QJsonDocument(QJsonObject{{"format", 1}, {"release", "models-7"}, {"models", models}}).toJson());
    }
    {
        QString why;
        if (!ai::Engine::instance().ensureLoaded(&why))
            info(QStringLiteral("NOTE  the fake engine did not load first: ") + why);
    }
    readerTests();
    modelTests(voicesOk);
    sessionTests(fakeOnnx, voicesOk);
    std::printf("%d failure(s)\n", failures);
    return failures;
}
