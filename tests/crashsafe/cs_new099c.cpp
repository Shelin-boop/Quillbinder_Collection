// The system test, 0.99.0 (item 124): Read Aloud (S-J01 to S-J05). The speech is the fake AI engine's (QB_AI_ENGINE_LIB, set by the
// runner's main for these cases) and its sound output counts frames and plays nothing; the catalog of models is a file of the case.
#include "cs.h"
#include "../engine_names.h"   // (Windows 0.100.0: the engines' file names per system)

#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/ModelMemory.h"
#include "core/ReadAloud.h"
#include "core/ReadAloudPresets.h"
#include "core/SystemMemory.h"
#include "core/Zip.h"
#include "ui/MainWindow.h"
#include "ui/ReadAloudController.h"
#include "ui/TextEditor.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QLibrary>
#include <QMenu>
#include <QSignalSpy>
#include <QTest>
#include <QToolButton>

namespace cs {

using namespace qb;
using namespace qb::readaloud;

namespace {

typedef void (*OutStats)(int *, long long *, int *, int *, int *, int *);
typedef void (*OutScale)(double);
OutStats g_outStats = nullptr;
OutScale g_outScale = nullptr;
void setScale(double x) { if (g_outScale) g_outScale(x); }
long long outWritten() { long long v = 0; if (g_outStats) g_outStats(nullptr, &v, nullptr, nullptr, nullptr, nullptr); return v; }
int outOpens() { int v = 0; if (g_outStats) g_outStats(&v, nullptr, nullptr, nullptr, nullptr, nullptr); return v; }
bool outPaused() { int v = 0; if (g_outStats) g_outStats(nullptr, nullptr, &v, nullptr, nullptr, nullptr); return v != 0; }
bool outStopped() { int v = 0; if (g_outStats) g_outStats(nullptr, nullptr, nullptr, &v, nullptr, nullptr); return v != 0; }

QAction *findAct(QMenu *m, const QString &name)
{
    for (QAction *a : m->actions())
        if (a->objectName() == name)
            return a;
    return nullptr;
}

struct Ra {
    MainWindow *w = nullptr;
    Controller *ctl = nullptr;
    TextEditor *ed = nullptr;
    QString body;
};

QByteArray wavOf(int rate, int samples);

// 0.100.0: the stand-in files of Kokoro's English model (tests/data/fake-kokoro.onnx and a voices file of two voices) in the model folder;
// the sizes are those of the files, the catalog entry of raUp names them
static bool makeKokoroFiles(qint64 *onnxSize, qint64 *voicesSize)
{
    const QString onnx = ctx().sourceDir + QStringLiteral("/tests/data/fake-kokoro.onnx");
    if (!QFileInfo::exists(onnx))
        return false;
    QByteArray header = "{'descr': '<f4', 'fortran_order': False, 'shape': (510, 1, 256), }";
    while ((10 + header.size() + 1) % 64 != 0)
        header += ' ';
    header += '\n';
    QByteArray npy("\x93NUMPY\x01\x00", 8);
    npy.append(char(header.size() & 0xff)).append(char(header.size() >> 8));
    npy += header + QByteArray(510 * 256 * 4, '\0');
    const QString dir = ai::modelDir(QStringLiteral("kokoro-en"));
    QDir().mkpath(dir);
    QFile::remove(dir + QStringLiteral("/kokoro.onnx"));
    QFile::copy(onnx, dir + QStringLiteral("/kokoro.onnx"));
    {
        ZipWriter z(dir + QStringLiteral("/voices.npz"));
        z.addFile(QStringLiteral("af_heart.npy"), npy, false);
        z.addFile(QStringLiteral("am_michael.npy"), npy, false);
        z.close();
    }
    writeText(dir + QStringLiteral("/.checked"), "ok");
    *onnxSize = QFileInfo(dir + QStringLiteral("/kokoro.onnx")).size();
    *voicesSize = QFileInfo(dir + QStringLiteral("/voices.npz")).size();
    return true;
}

bool raUp(Ra &r, const QString &body)
{
    const QString catalogFile = qEnvironmentVariable("QB_AI_CATALOG");
    auto modelJson = [](const QString &id, const QString &title, const QString &engine, const QStringList &langs, const QStringList &voices, int memoryMB) {
        QJsonArray ls, vs;
        for (const QString &l : langs)
            ls << l;
        for (const QString &v : voices)
            vs << v;
        return QJsonObject{{"id", id}, {"title", title}, {"kinds", QJsonArray{"tts"}}, {"engine", engine}, {"languages", ls}, {"voices", vs},
                           {"memoryMB", memoryMB}, {"sizeMB", 2}, {"model", "talker.gguf"}, {"extra", "tok.gguf"}, {"license", "MIT"},
                           {"files", QJsonArray{QJsonObject{{"name", "talker.gguf"}, {"asset", id + "--t"}, {"size", 2000}, {"sha256", "00"}},
                                                QJsonObject{{"name", "tok.gguf"}, {"asset", id + "--k"}, {"size", 500}, {"sha256", "00"}}}}};
    };
    const QJsonArray models{
        modelJson(QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("Qwen3-TTS 1.7B Q8"), QStringLiteral("qwen3-tts"), {QStringLiteral("en")}, {}, 50),
        modelJson(QStringLiteral("qwen3-tts-1.7b-q4"), QStringLiteral("Qwen3-TTS 1.7B"), QStringLiteral("qwen3-tts"), {QStringLiteral("en"), QStringLiteral("de")}, {}, 100000000)};
    // 0.100.0: Kokoro (S-J06); its files are made by that case
    QJsonArray withKokoro = models;
    qint64 kOnnx = 0, kVoices = 0;
    if (!makeKokoroFiles(&kOnnx, &kVoices))
        kOnnx = kVoices = 1;
    withKokoro.append(QJsonObject{{"id", "kokoro-en"}, {"title", "Kokoro"}, {"kinds", QJsonArray{"tts"}}, {"engine", "kokoro"}, {"languages", QJsonArray{"en"}},
                                  {"voices", QJsonArray{"af_heart", "am_michael"}}, {"memoryMB", 50}, {"sizeMB", 1}, {"model", "kokoro.onnx"}, {"extra", "voices.npz"},
                                  {"license", "Apache-2.0"}, {"files", QJsonArray{QJsonObject{{"name", "kokoro.onnx"}, {"asset", "k--o"}, {"size", kOnnx}, {"sha256", "00"}},
                                                                                  QJsonObject{{"name", "voices.npz"}, {"asset", "k--v"}, {"size", kVoices}, {"sha256", "00"}}}}});
    QDir().mkpath(QFileInfo(catalogFile).absolutePath());
    writeText(catalogFile, QJsonDocument(QJsonObject{{"format", 1}, {"release", "models-5"}, {"models", withKokoro}}).toJson());
    for (const QString &id : {QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("qwen3-tts-1.7b-q4")}) {
        writeText(ai::modelDir(id) + QStringLiteral("/talker.gguf"), QByteArray(2000, 'm'));
        writeText(ai::modelDir(id) + QStringLiteral("/tok.gguf"), QByteArray(500, 't'));
        writeText(ai::modelDir(id) + QStringLiteral("/.checked"), "ok");
    }
    // 0.100.0: Qwen3-TTS needs the reference clips of the voice pack; four voices of English are there (the others are not)
    for (const QString &v : {QStringLiteral("female1"), QStringLiteral("female2"), QStringLiteral("female3"), QStringLiteral("male1")})
        for (const QString &st : styleIds())
            writeText(voicesDir(QStringLiteral("en")) + QLatin1Char('/') + v + QLatin1Char('-') + st + QStringLiteral(".wav"), wavOf(24000, 24000));
    const QString fakeLib = ctx().buildDir + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI);
    g_outStats = reinterpret_cast<OutStats>(QLibrary(fakeLib).resolve("qbai_fake_out_stats"));
    g_outScale = reinterpret_cast<OutScale>(QLibrary(fakeLib).resolve("qbai_fake_out_set_scale"));
    check(g_outStats && g_outScale, QStringLiteral("(the fake engine's sound functions)"));
    QString why;
    check(ai::Engine::instance().ensureLoaded(&why), QStringLiteral("(the fake engine loads)"), why);
    Config::forceAndroid(0);
    Config::instance().reload();
    Settings s;
    s.barShown = true;
    s.settingsOpened = true;
    Config::instance().set(s);
    modelmem::ModelMemory::instance().reset();
    Session::forgetModels();
    r.w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1400, 800);
    if (!r.w || !r.w->project())
        return false;
    r.ctl = r.w->readAloud();
    r.ed = showDoc(r.w, textItems(r.w->project()).value(3));
    if (!r.ctl || !r.ed)
        return false;
    r.body = body;
    r.ed->setPlainText(body);
    r.ed->setFocus();
    settle(200);
    setScale(8);
    return true;
}

QByteArray wavOf(int rate, int samples)
{
    QByteArray d;
    auto le = [&](quint32 v, int n) { for (int i = 0; i < n; ++i) d.append(char((v >> (8 * i)) & 0xff)); };
    d += "RIFF"; le(36 + samples * 2, 4); d += "WAVEfmt "; le(16, 4); le(1, 2); le(1, 2); le(rate, 4); le(rate * 2, 4); le(2, 2); le(16, 2);
    d += "data"; le(samples * 2, 4);
    for (int i = 0; i < samples; ++i) le(quint16(qint16(3000 * ((i / 20) % 2 ? 1 : -1))), 2);
    return d;
}

const QString kBody = QStringLiteral("Alpha is first. Beta is second. Gamma is third.");

} // namespace

void caseSJ01()   // marked text
{
    Ra r;
    if (!raUp(r, kBody))
        return;
    QList<QPair<int, int>> seen;
    QObject::connect(&r.ctl->session(), &Session::sentence, [&](int a, int b) { if (b > 0) seen << qMakePair(a, b); });
    QTextCursor sel = r.ed->textCursor();
    sel.setPosition(kBody.indexOf(QLatin1String("Gamma")));
    sel.setPosition(kBody.size(), QTextCursor::KeepAnchor);
    r.ed->setTextCursor(sel);
    QSignalSpy fin(&r.ctl->session(), &Session::finished);
    r.ctl->playAction()->trigger();
    check(waitFor([&] { return !fin.isEmpty(); }, 10000), QStringLiteral("the reading of the marked text ends"));
    check(seen.size() == 1 && seen.value(0).first == kBody.indexOf(QLatin1String("Gamma")), QStringLiteral("only the marked sentence is read"), QString::number(seen.size()));
    check(r.ed->readingLength() == 0 && r.ctl->session().state() == Session::Idle, QStringLiteral("the mark is gone at the end"));
    check(outWritten() > 0 && outOpens() > 0, QStringLiteral("sound reached the output"));
    // a mark over two sentences
    seen.clear();
    fin.clear();
    sel.setPosition(kBody.indexOf(QLatin1String("Alpha")));
    sel.setPosition(kBody.indexOf(QLatin1String("Gamma")), QTextCursor::KeepAnchor);
    r.ed->setTextCursor(sel);
    r.ctl->playAction()->trigger();
    check(waitFor([&] { return !fin.isEmpty(); }, 10000) && seen.size() == 2, QStringLiteral("two marked sentences: both are read, the third is not"), QString::number(seen.size()));
    shot(r.w, QStringLiteral("j01"));
    finishProject(r.w);
}

void caseSJ02()   // from the cursor
{
    Ra r;
    if (!raUp(r, kBody))
        return;
    QList<int> starts;
    QObject::connect(&r.ctl->session(), &Session::sentence, [&](int a, int b) { if (b > 0) starts << a; });
    QTextCursor cur = r.ed->textCursor();
    cur.setPosition(kBody.indexOf(QLatin1String("Beta")));
    r.ed->setTextCursor(cur);
    QSignalSpy fin(&r.ctl->session(), &Session::finished);
    r.ctl->playAction()->trigger();
    // (0.100.0, STF4b: the first Play may check the AI engine in a work thread first: the reading starts when that is done)
    check(waitFor([&] { return r.ctl->session().state() != Session::Idle || !fin.isEmpty(); }, 10000),
          QStringLiteral("Play with nothing marked starts reading"));
    check(waitFor([&] { return !fin.isEmpty(); }, 10000), QStringLiteral("(the reading ends)"));
    check(starts == QList<int>({int(kBody.indexOf(QLatin1String("Beta"))), int(kBody.indexOf(QLatin1String("Gamma")))}), QStringLiteral("from the cursor to the end: Beta, then Gamma"), QString::number(starts.size()));
    // the mark follows the sentences in the editor
    setScale(2);
    cur.setPosition(0);
    r.ed->setTextCursor(cur);
    r.ctl->playAction()->trigger();
    check(waitFor([&] { return r.ed->readingLength() > 0; }, 8000), QStringLiteral("the first sentence is marked in the editor"));
    bool exact = false;
    for (const QTextEdit::ExtraSelection &x : r.ed->extraSelections())
        exact = exact || (x.cursor.selectionStart() == 0 && x.cursor.selectedText() == QLatin1String("Alpha is first."));
    check(exact, QStringLiteral("the mark is a highlight of exactly that sentence"));
    shot(r.w, QStringLiteral("j02-marked"));
    setScale(40);
    check(waitFor([&] { return r.ctl->session().state() == Session::Idle; }, 10000), QStringLiteral("(the reading ends)"));
    finishProject(r.w);
}

void caseSJ03()   // Pause and Stop
{
    Ra r;
    if (!raUp(r, kBody))
        return;
    setScale(2);
    r.ctl->playAction()->trigger();
    check(waitFor([&] { return r.ctl->session().state() == Session::Playing && r.ed->readingLength() > 0; }, 8000), QStringLiteral("(playing, a sentence marked)"));
    check(r.ctl->playAction()->text() == QLatin1String("Pause") && r.ctl->stopAction()->isEnabled(), QStringLiteral("while it plays the button says Pause, Stop is on"));
    r.ctl->playAction()->trigger();
    check(r.ctl->session().state() == Session::Paused && outPaused() && r.ctl->playAction()->text() == QLatin1String("Resume"), QStringLiteral("Pause pauses the sound"));
    const int at = r.ed->readingStart();
    settle(400);
    check(r.ed->readingStart() == at, QStringLiteral("the mark stands still while paused"));
    shot(r.w, QStringLiteral("j03-paused"));
    r.ctl->playAction()->trigger();
    check(r.ctl->session().state() == Session::Playing && !outPaused(), QStringLiteral("Play again goes on"));
    QSignalSpy fin(&r.ctl->session(), &Session::finished);
    r.ctl->stopAction()->trigger();
    check(r.ctl->session().state() == Session::Idle && r.ed->readingLength() == 0 && outStopped() && !fin.isEmpty(), QStringLiteral("Stop ends the reading, clears the mark and the sound"));
    check(!r.ctl->stopAction()->isEnabled(), QStringLiteral("Stop is off again"));
    // typing stops a reading
    setScale(40);
    r.ctl->playAction()->trigger();
    check(waitFor([&] { return r.ctl->session().state() == Session::Playing; }, 8000), QStringLiteral("(reading, to be changed)"));
    setScale(0);
    r.ed->textCursor().insertText(QStringLiteral("x"));
    check(r.ctl->session().state() == Session::Idle, QStringLiteral("a change in the text stops the reading"));
    finishProject(r.w);
}

void caseSJ04()   // a voice whose clips are not installed is greyed
{
    Ra r;
    if (!raUp(r, kBody))
        return;
    // 0.100.0: the drop-down lists the voices as presets ("readAloudPreset:<id>"; the six neutral voices are ticked at first); a voice whose
    // clips are not installed is greyed with the reason
    r.ctl->fillMenu();
    QMenu *m = r.ctl->voiceMenu();
    auto presetAct = [&](const QString &voice, const QString &style) { return findAct(m, QStringLiteral("readAloudPreset:") + presets::builtInId(QStringLiteral("en"), voice, style)); };
    check(presetAct(QStringLiteral("female1"), QStringLiteral("neutral")) && presetAct(QStringLiteral("female1"), QStringLiteral("neutral"))->isEnabled(), QStringLiteral("Female 1 is on (its clips are installed)"));
    QAction *male2 = presetAct(QStringLiteral("male2"), QStringLiteral("neutral"));
    check(male2 && !male2->isEnabled() && male2->toolTip().contains(QLatin1String("Voice not installed yet")), QStringLiteral("a voice whose clips are not installed is greyed with the reason"),
          male2 ? male2->toolTip() : QString());
    // the three styles of a voice are the points of the grid (calm, neutral, action): with Qwen3-TTS (it has style control) each is available
    const ai::CatalogModel *qwen = ai::Catalog::builtIn().model(QStringLiteral("qwen3-tts-1.7b-q8"));
    bool stylesOn = qwen != nullptr;
    for (const QString &st : styleIds())
        stylesOn = stylesOn && styleAvailability(qwen, QStringLiteral("en"), QStringLiteral("female1"), st).ok
                   && pointAvailability(qwen, QStringLiteral("en"), QStringLiteral("female1"), stylePoint(st)).ok;
    check(stylesOn, QStringLiteral("the three styles of the voice pack are on (Qwen3-TTS has style control)"));
    m->popup(r.ctl->voiceButton()->mapToGlobal(QPoint(0, r.ctl->voiceButton()->height())));
    settle(250);
    shot(m, QStringLiteral("j04-menu"));
    m->hide();
    // chosen anyway (from the settings file): Play tells why and does not start
    Settings s = Config::instance().get();
    s.voice = QStringLiteral("male2");
    Config::instance().set(s);
    QStringList said;
    QObject::connect(r.ctl, &Controller::message, [&](const QString &t) { said << t; });
    r.ctl->playAction()->trigger();
    settle(400);
    check(r.ctl->session().state() == Session::Idle && !said.isEmpty() && said.join(QLatin1Char(' ')).contains(QLatin1String("not installed")),
          QStringLiteral("Play with that voice does not start and says why"), said.join(QLatin1String(" | ")));
    s.voice = QStringLiteral("female1");
    Config::instance().set(s);
    finishProject(r.w);
}

void caseSJ05()   // a model that does not fit is refused with its reason
{
    Ra r;
    if (!raUp(r, kBody))
        return;
    QStringList said;
    QObject::connect(r.ctl, &Controller::message, [&](const QString &t) { said << t; });
    writeText(ai::modelsRoot() + QStringLiteral("/read-aloud-voices/female1-neutral.wav"), wavOf(24000, 24000));   // the voice of the big model exists
    writeText(ai::modelsRoot() + QStringLiteral("/read-aloud-voices/female1-neutral.txt"), "A reference sentence.");
    const int opensBefore = outOpens();
    Settings s = Config::instance().get();
    s.model = QStringLiteral("qwen3-tts-1.7b-q4");
    Config::instance().set(s);
    r.ctl->playAction()->trigger();
    settle(600);
    check(r.ctl->session().state() == Session::Idle && outOpens() == opensBefore, QStringLiteral("a model larger than the memory is not loaded, nothing plays"));
    const QString all = said.join(QLatin1String(" | "));
    check(!said.isEmpty() && (all.contains(QLatin1String("memory"), Qt::CaseInsensitive) || all.contains(QLatin1String("fit"), Qt::CaseInsensitive)), QStringLiteral("the writer is told why"), all);
    shot(r.w, QStringLiteral("j05-refused"));
    // the rule over 80 % with the small model
    s.model = QStringLiteral("qwen3-tts-1.7b-q8");
    s.device = QStringLiteral("cpu");   // RAM is the memory of the rule
    Config::instance().set(s);
    said.clear();
    Session::forgetModels();
    modelmem::ModelMemory::instance().reset();
    sysmem::setFakeRam({1000 * 1000 * 1000LL, 100 * 1000 * 1000LL});   // 90 % used
    r.ctl->playAction()->trigger();
    settle(600);
    const QString all2 = said.join(QLatin1String(" | "));
    check(r.ctl->session().state() == Session::Idle && all2.contains(QLatin1String("Not enough memory"), Qt::CaseInsensitive), QStringLiteral("over 80 % of the memory used: refused with the reason"), all2);
    sysmem::clearFakeRam();
    said.clear();
    setScale(40);
    QSignalSpy fin(&r.ctl->session(), &Session::finished);
    r.ctl->playAction()->trigger();
    check(waitFor([&] { return !fin.isEmpty(); }, 10000), QStringLiteral("with the memory free again the same model reads"), said.join(QLatin1String(" | ")));
    finishProject(r.w);
}

// 0.100.0 (item 141): the setting "Kokoro" makes Kokoro read, with the stand-in model (tests/data/fake-kokoro.onnx) behind libqbkokoro and
// ONNX Runtime; the sound is the fake engine's. Skipped with a line when libqbkokoro, ONNX Runtime or espeak-ng's data is not built.
void caseSJ06()
{
    const QString lib = ctx().buildDir + QStringLiteral("/qbkokoro/" QB_TEST_QBKOKORO), ort = ctx().buildDir + QStringLiteral("/onnxruntime/lib/" QB_TEST_ORT);
    QString data;
    for (const QString &d : {ctx().buildDir + QStringLiteral("/espeak-ng/data-min"), QStringLiteral("/usr/lib/x86_64-linux-gnu/espeak-ng-data"), QStringLiteral("/usr/share/espeak-ng-data")})
        if (data.isEmpty() && QFileInfo(d).isDir())
            data = d;
    const QString onnx = ctx().sourceDir + QStringLiteral("/tests/data/fake-kokoro.onnx");
    if (!QFileInfo::exists(lib) || !QFileInfo::exists(ort) || data.isEmpty() || !QFileInfo::exists(onnx)) {
        note(QStringLiteral("SKIP  S-J06: libqbkokoro, ONNX Runtime, espeak-ng's data or the stand-in model is not there"));
        return;
    }
    qputenv("QB_KOKORO_ENGINE_LIB", lib.toUtf8());
    qputenv("QB_KOKORO_ORT_LIB", ort.toUtf8());
    qputenv("QB_KOKORO_ESPEAK_DATA", data.toUtf8());
    Ra r;
    if (!raUp(r, kBody))
        return;
    Settings s = Config::instance().get();
    s.engine = QStringLiteral("kokoro");
    s.language = QStringLiteral("en");
    s.voice = QStringLiteral("female1");
    Config::instance().set(s);
    Session::forgetModels();
    modelmem::ModelMemory::instance().reset();
    setScale(40);
    QStringList said;
    QObject::connect(r.ctl, &Controller::message, [&](const QString &t) { said << t; });
    QSignalSpy fin(&r.ctl->session(), &Session::finished);
    r.ctl->playAction()->trigger();
    check(waitFor([&] { return !fin.isEmpty(); }, 15000) && r.ctl->session().usedModelId() == QLatin1String("kokoro-en"),
          QStringLiteral("the setting Kokoro: the text is read with Kokoro's model"), r.ctl->session().usedModelId() + QLatin1Char(' ') + said.join(QLatin1String(" | ")));
    check(outWritten() > 0, QStringLiteral("... its sound reached the output"));
    finishProject(r.w);
}

} // namespace cs
