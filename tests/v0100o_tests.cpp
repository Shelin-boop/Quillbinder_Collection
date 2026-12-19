// 0.100.0, audit fixes of the AI models and downloads and of Read Aloud (findings MODELS-1 to MODELS-11, READALOUD-1 to READALOUD-9).
// Each block names the finding it checks; the checks fail without the fix.
//   xvfb-run -a ./qb_v0100o_tests /tmp/shots
#include "engine_names.h"
#include "core/AiCatalog.h"
#include "core/AiModelInfo.h"
#include "core/ModelMemory.h"
#include "core/Pronunciation.h"
#include "core/ReadAloud.h"
#include "core/ReadAloudAudio.h"
#include "core/SystemMemory.h"
#include "core/Zip.h"
#include "ui/AiDownloads.h"
#include "ui/AiEngineBar.h"
#include "ui/AiModelWindow.h"
#include "ui/AiModelForm.h"
#include "ui/ReadAloudController.h"
#include "ui/ReadAloudPage.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QLabel>
#include <QProgressBar>
#include <QSlider>
#include <QPushButton>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>

using namespace qb;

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
static bool writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
static QByteArray readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// ------------------------------------------------------------------ a small HTTP server for the downloads (as in v0100f)

class Server : public QTcpServer
{
public:
    QMap<QString, QByteArray> files;
    QMap<QString, int> failFirst;      // a path: its first n requests are answered with a 503 and a small page
    QStringList log;                   // "path range status"
    explicit Server(QObject *parent = nullptr) : QTcpServer(parent)
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = nextPendingConnection()) {
                auto *buf = new QByteArray;
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
                connect(s, &QObject::destroyed, [buf] { delete buf; });
                connect(s, &QTcpSocket::readyRead, this, [this, s, buf] {
                    buf->append(s->readAll());
                    if (buf->contains("\r\n\r\n"))
                        answer(s, *buf);
                });
            }
        });
    }

private:
    void answer(QTcpSocket *s, const QByteArray &req)
    {
        const QList<QByteArray> lines = req.split('\n');
        const QString path = QString::fromLatin1(lines.value(0).split(' ').value(1));
        QString range;
        for (const QByteArray &l : lines)
            if (l.toLower().startsWith("range:"))
                range = QString::fromLatin1(l.mid(6)).trimmed();
        const QString key = path.mid(1);
        auto reply = [&](int status, const QByteArray &head, const QByteArray &body) {
            const char *name = status == 206 ? " Partial Content" : status == 503 ? " Service Unavailable" : status == 404 ? " Not Found" : " OK";
            s->write("HTTP/1.1 " + QByteArray::number(status) + name + "\r\n" + head + "Content-Length: " + QByteArray::number(body.size())
                     + "\r\nConnection: close\r\n\r\n" + body);
            s->flush();
            s->disconnectFromHost();
            log << key + QLatin1Char(' ') + range + QLatin1Char(' ') + QString::number(status);
        };
        if (failFirst.value(key) > 0) {
            --failFirst[key];
            reply(503, "Content-Type: text/html\r\n", "<html><body>Service Unavailable, try again later.</body></html>");
            return;
        }
        const QByteArray data = files.value(key);
        if (data.isEmpty()) {
            reply(404, QByteArray(), "<html>not found</html>");
        } else if (!range.isEmpty()) {
            const qint64 from = range.mid(range.indexOf(QLatin1Char('=')) + 1).section(QLatin1Char('-'), 0, 0).toLongLong();
            reply(206, "Content-Range: bytes " + QByteArray::number(from) + "-" + QByteArray::number(data.size() - 1) + "/"
                           + QByteArray::number(data.size()) + "\r\n", data.mid(from));
        } else {
            reply(200, QByteArray(), data);
        }
    }
};

static QString sha(const QByteArray &d) { return QString::fromLatin1(QCryptographicHash::hash(d, QCryptographicHash::Sha256).toHex()); }
static QByteArray pattern(int size, int seed)
{
    QByteArray b(size, 0);
    for (int i = 0; i < size; ++i)
        b[i] = char((i * 31 + seed + (i >> 8)) & 0xff);
    return b;
}
static bool waitFor(const std::function<bool()> &done, int ms = 20000)
{
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < ms)
        QTest::qWait(10);
    return done();
}

// puts a catalog model on the disk as a finished download does
static void installByHand(const QString &id, const QMap<QString, QByteArray> &served)
{
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(id);
    if (!m)
        return;
    for (const ai::CatalogFile &f : m->files)
        writeFile(ai::modelDir(id) + QLatin1Char('/') + f.name, served.value(f.asset));
    writeFile(ai::modelDir(id) + QStringLiteral("/.checked"), "checked\n");
}
static bool finishedOk(QSignalSpy &spy, bool *ok = nullptr, QString *msg = nullptr)
{
    if (!(spy.count() > 0 || spy.wait(30000)))
        return false;
    if (ok)
        *ok = spy.last().value(1).toBool();
    if (msg)
        *msg = spy.last().value(2).toString();
    return true;
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_DATA_DIR", (home.path() + QLatin1String("/appdata")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    QLocale::setDefault(QLocale::c());
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100oTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100oTest"));

    // the checks' catalog (written before anything reads the catalog): the voice model with a size that does not fit a small computer,
    // the style pack of English, and two models for the downloads
    QMap<QString, QByteArray> served;     // what the server holds, by asset
    const QString work = home.path() + QStringLiteral("/work");
    QDir().mkpath(work);
    QJsonArray models;
    auto addModel = [&](const QString &id, const QString &kind, const QString &engine, const QStringList &langs, int memoryMB, const QString &file,
                        const QByteArray &data) {
        const QString asset = id + QStringLiteral("--") + file;
        served.insert(asset, data);
        QJsonArray l;
        for (const QString &c : langs)
            l << c;
        QJsonObject f{{"name", file}, {"asset", asset}, {"size", double(data.size())}, {"sha256", sha(data)}};
        models << QJsonObject{{"id", id}, {"title", id}, {"summary", "A model of the checks."}, {"kinds", QJsonArray{kind}}, {"engine", engine},
                              {"languages", l}, {"license", "Apache-2.0"}, {"nonCommercial", false}, {"sizeMB", 1}, {"memoryMB", memoryMB},
                              {"model", file}, {"files", QJsonArray{f}}};
    };
    addModel(QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("tts"), QStringLiteral("qwen3-tts"), {QStringLiteral("en")}, 5800, QStringLiteral("m.gguf"), pattern(4000, 1));
    {   // a small voice
        const QByteArray k1 = pattern(3000, 7), k2 = pattern(2000, 8);
        served.insert(QStringLiteral("pocket-en--k"), k1);
        served.insert(QStringLiteral("pocket-en--v"), k2);
        QJsonArray files{QJsonObject{{"name", "model.safetensors"}, {"asset", "pocket-en--k"}, {"size", double(k1.size())}, {"sha256", sha(k1)}}}, voices;
        for (const char *v : {"anna", "bella", "cora", "dan", "eric", "finn"}) {
            files.append(QJsonObject{{"name", QStringLiteral("voice-%1.safetensors").arg(QLatin1String(v))}, {"asset", "pocket-en--v"}, {"size", double(k2.size())}, {"sha256", sha(k2)}});
            voices.append(QLatin1String(v));
        }
        models << QJsonObject{{"id", "pocket-en"}, {"title", "Pocket TTS, English"}, {"summary", "The small voice of the checks."}, {"kinds", QJsonArray{"tts"}},
                              {"engine", "pocket-tts"}, {"languages", QJsonArray{"en"}}, {"voices", voices},
                              {"license", "CC-BY-4.0"}, {"nonCommercial", false}, {"sizeMB", 1}, {"memoryMB", 450}, {"model", "model.safetensors"}, {"files", files}};
    }
    QByteArray stylesZip;
    {
        const QString zipPath = work + QStringLiteral("/styles-en.zip");
        ZipWriter zw(zipPath);
        zw.addFile(QStringLiteral("styles.json"), QByteArrayLiteral("{\"format\":1,\"text\":\"The reference text.\"}"));
        zw.addFile(QStringLiteral("female1-e3x3.wav"), pattern(5000, 3));
        zw.close();
        QFile zf(zipPath);
        (void)zf.open(QIODevice::ReadOnly);
        stylesZip = zf.readAll();
    }
    addModel(QStringLiteral("styles-en"), QStringLiteral("stylepack"), QString(), {QStringLiteral("en")}, 0, QStringLiteral("read-aloud-styles-en.zip"), stylesZip);
    addModel(QStringLiteral("t-dl"), QStringLiteral("asr"), QStringLiteral("whisper"), {QStringLiteral("*")}, 100, QStringLiteral("d.bin"), pattern(400000, 4));
    addModel(QStringLiteral("t-dl2"), QStringLiteral("asr"), QStringLiteral("whisper"), {QStringLiteral("*")}, 100, QStringLiteral("e.bin"), pattern(400000, 5));
    addModel(QStringLiteral("t-big"), QStringLiteral("asr"), QStringLiteral("whisper"), {QStringLiteral("*")}, 100, QStringLiteral("b.bin"), pattern(40 << 20, 6));
    {
        const QString catalogFile = work + QStringLiteral("/catalog.json");
        QFile cf(catalogFile);
        (void)cf.open(QIODevice::WriteOnly);
        cf.write(QJsonDocument(QJsonObject{{"format", 1}, {"release", "models-t"}, {"models", models}}).toJson());
        cf.close();
        qputenv("QB_AI_CATALOG", catalogFile.toUtf8());
        // an engine of the small voices that counts as usable: Automatic uses one only then (KOKORO-6)
        qputenv("QB_VOICE_ENGINE_LIB", (QStringLiteral(QB_TEST_BUILD_DIR) + QStringLiteral("/tests/fake-voice-engine/" QB_TEST_QBVOICE "")).toUtf8());
    }

    QApplication app(argc, argv);
    const qint64 GB = 1024LL * 1024 * 1024;
    sysmem::setFakeRam(sysmem::Figures{16 * GB, 12 * GB});
    Server server;
    server.files = served;
    server.listen(QHostAddress::LocalHost);
    const QByteArray base = QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort()).toUtf8();
    qputenv("QB_AI_MODEL_SOURCE", base);
    qputenv("QB_AI_ENGINE_SOURCE", base);
    AiDownloads &dl = AiDownloads::instance();

    // ---------------------------------------------------------------- MODELS-1 / READALOUD-5, MODELS-2
    std::printf("---- the files of removed models\n");
    {
        const QString root = ai::modelsRoot();
        writeFile(root + QStringLiteral("/read-aloud-voices/en/a-b.wav"), QByteArray(100, 'x'));
        writeFile(root + QStringLiteral("/read-aloud-styles/en/a-b.wav"), QByteArray(100, 'x'));
        writeFile(root + QStringLiteral("/read-aloud-styles.new/en/a.wav"), QByteArray(100, 'x'));
        writeFile(root + QStringLiteral("/old-model/a.bin"), QByteArray(100, 'x'));
        QTemporaryDir outside;
        writeFile(outside.path() + QStringLiteral("/keep.txt"), QByteArray(50, 'k'));
        const bool linked = QFile::link(outside.path(), root + QStringLiteral("/my-models"));
        ai::setRemovedFilesProvider({});
        QStringList names;
        for (const ai::RemovedFile &r : ai::removedModelFiles())
            names << r.label;
        names.sort();
        check(names == QStringList{QStringLiteral("old-model")},
              QStringLiteral("without a provider the list holds neither the installed voice and style packs nor a link (MODELS-1, MODELS-2)"),
              names.join(QLatin1Char(',')));
        check(!ai::removeRemovedFile(root + QStringLiteral("/read-aloud-voices")) && QFileInfo::exists(root + QStringLiteral("/read-aloud-voices/en/a-b.wav")),
              QStringLiteral("the installed voices are never removed as leftovers"));
        // (the app's own folder of a tablet does not take a symbolic link: nothing to offer or keep there; checked on Linux)
        if (!linked)
            std::printf("SKIP  a linked folder: this system makes no symbolic link in the app's folder (checked on Linux)\n");
        else
        check(linked && !ai::removeRemovedFile(root + QStringLiteral("/my-models")) && QFileInfo::exists(outside.path() + QStringLiteral("/keep.txt")),
              QStringLiteral("a linked folder is not offered and its target is untouched"));
        QFile::remove(root + QStringLiteral("/my-models"));
        QTemporaryDir target2;
        writeFile(target2.path() + QStringLiteral("/data.bin"), QByteArray(10, 'd'));
        const QString link2 = root + QStringLiteral("/linked-one");
        const bool link2Made = QFile::link(target2.path(), link2);
        if (!link2Made)
            std::printf("SKIP  (no symbolic link in the app's folder: the removal of a link is checked on Linux)\n");
        else
        check(link2Made, QStringLiteral("(a link is made)"));
        check(ai::removePathNoFollow(link2) && !QFileInfo(link2).isSymLink() && QFileInfo::exists(target2.path() + QStringLiteral("/data.bin")),
              QStringLiteral("removing a path that is a link removes the link and never what it points to (MODELS-2)"));
        check(ai::removeRemovedFile(root + QStringLiteral("/old-model")) && !QFileInfo::exists(root + QStringLiteral("/old-model")),
              QStringLiteral("a real leftover is still removed"));
        QDir(root + QStringLiteral("/read-aloud-voices")).removeRecursively();
        QDir(root + QStringLiteral("/read-aloud-styles")).removeRecursively();
        QDir(root + QStringLiteral("/read-aloud-styles.new")).removeRecursively();
    }

    // ---------------------------------------------------------------- MODELS-3
    std::printf("---- Remove These Files asks first\n");
    {
        const QString root = ai::modelsRoot();
        writeFile(root + QStringLiteral("/old-a/a.bin"), QByteArray(2000, 'a'));
        writeFile(root + QStringLiteral("/old-b/b.bin"), QByteArray(3000, 'b'));
        AiModelWindow win({});
        win.show();
        QTest::qWaitFor([&] { return win.leftoverCount() == 2 && win.leftoverTicked().size() == 2; }, 5000); // (405: waits for the state, at most 5 s)
        check(win.leftoverCount() == 2 && win.leftoverTicked().size() == 2, QStringLiteral("both rows are listed and ticked"),
              QString::number(win.leftoverCount()));
        auto *btn = win.findChild<QPushButton *>(QStringLiteral("aiWindowRemoveLeftovers"));
        bool asked = false;
        QTimer::singleShot(200, [&asked] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                asked = box->objectName() == QLatin1String("aiRemoveLeftoversAsk") && box->defaultButton() == box->button(QMessageBox::No)
                        && box->text().contains(QLatin1String("old-a"));
                box->button(QMessageBox::No)->click();
            }
        });
        btn->click();
        check(asked && QFileInfo::exists(root + QStringLiteral("/old-a/a.bin")) && QFileInfo::exists(root + QStringLiteral("/old-b/b.bin")),
              QStringLiteral("a click asks first (default No), naming the items; No removes nothing (MODELS-3)"));
        win.setLeftoverTicked(QStringLiteral("old-b"), false);
        QTimer::singleShot(200, [] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                box->button(QMessageBox::Yes)->click();
        });
        btn->click();
        check(!QFileInfo::exists(root + QStringLiteral("/old-a")) && QFileInfo::exists(root + QStringLiteral("/old-b/b.bin")),
              QStringLiteral("only the ticked rows are removed after Yes"));
        ai::removeRemovedFile(root + QStringLiteral("/old-b"));
    }

    // ---------------------------------------------------------------- MODELS-10
    std::printf("---- the memory sentence\n");
    {
        const ai::CatalogModel *big = ai::Catalog::builtIn().model(QStringLiteral("qwen3-tts-1.7b-q8"));
        check(big && big->memoryMB >= 5000, QStringLiteral("(the voice model needs about 5.8 GB)"));
        if (big) {
            sysmem::setFakeRam(sysmem::Figures{qint64(6.8 * double(GB)), 3 * GB});
            const ai::Fit fit = ai::fitsThisComputer(*big);
            check(fit.kind == ai::Fit::TooLarge && fit.text.contains(QLatin1String("80 %")) && fit.text.contains(QLatin1String("5.4")),
                  QStringLiteral("5.8 GB on a computer with 6.8 GB: the sentence says the 80 % rule and its figure (5.4 GB)"), fit.text);
            const QString problem = ai::downloadProblem(*big);
            check(problem.contains(QLatin1String("80 %")), QStringLiteral("the Download button's reason says the rule too"), problem);
            modelmem::ModelMemory::instance().reportDeviceMemory(QStringLiteral("gpu:Test Card"), 16 * GB, 15 * GB);
            const ai::Fit onCard = ai::fitsThisComputer(*big);
            check(onCard.kind == ai::Fit::Fits && onCard.text.contains(QLatin1String("Test Card")) && !ai::downloadProblem(*big).contains(QLatin1String("80 %")),
                  QStringLiteral("a graphics card with room counts: the model fits (MODELS-10)"), onCard.text);
            modelmem::ModelMemory::instance().reportDeviceMemory(QStringLiteral("gpu:Test Card"), 0, 0);
            sysmem::setFakeRam(sysmem::Figures{16 * GB, 12 * GB});
        }
    }

    // ---------------------------------------------------------------- MODELS-4 / READALOUD-4
    std::printf("---- the style pack is downloaded and unpacked\n");
    {
        installByHand(QStringLiteral("qwen3-tts-1.7b-q8"), served);
        check(readaloud::stylePackWanted(QStringLiteral("en")) != nullptr, QStringLiteral("with a Qwen model installed the style pack of English is wanted"));
        QSignalSpy spy(&dl, &AiDownloads::finished);
        check(dl.ensureReadAloudPacks(QStringLiteral("en")), QStringLiteral("(no voice pack in this catalog: the style pack is what starts)"));
        bool ok = false;
        QString msg;
        check(finishedOk(spy, &ok, &msg) && ok, QStringLiteral("the style pack downloads"), msg);
        check(readaloud::stylePackInstalled(QStringLiteral("en")) && QFileInfo::exists(readaloud::stylesDir(QStringLiteral("en")) + QStringLiteral("/styles.json")),
              QStringLiteral("and is unpacked into read-aloud-styles/en (MODELS-4)"));
        check(readaloud::stylePackWanted(QStringLiteral("en")) == nullptr && !dl.ensureStylePack(QStringLiteral("en")),
              QStringLiteral("it is not wanted again"));
        // a pack that cannot be unpacked is told, not reported as installed
        const ai::CatalogModel *pack = ai::Catalog::builtIn().model(QStringLiteral("styles-en"));
        ai::removeModel(*pack);
        QDir(readaloud::stylesDir(QStringLiteral("en"))).removeRecursively();
    }

    // ---------------------------------------------------------------- MODELS-5
    std::printf("---- an error page is never written into a kept part\n");
    {
        const QByteArray whole = served.value(QStringLiteral("t-dl--d.bin"));
        const QString dir = ai::modelDir(QStringLiteral("t-dl"));
        // (a) nothing kept, the server answers 503 with a page: nothing is written, and the next try gets the right file
        server.failFirst[QStringLiteral("t-dl--d.bin")] = 1;
        QSignalSpy spy(&dl, &AiDownloads::finished);
        dl.download(QStringLiteral("t-dl"));
        bool ok = true;
        QString msg;
        check(finishedOk(spy, &ok, &msg) && !ok && msg.contains(QLatin1String("503")), QStringLiteral("a 503 fails the download and the message names the status"), msg);
        check(QFileInfo(dir + QStringLiteral("/d.bin.part")).size() == 0, QStringLiteral("the page of the error is not in the part file (MODELS-5 a)"),
              QString::number(QFileInfo(dir + QStringLiteral("/d.bin.part")).size()));
        spy.clear();
        dl.download(QStringLiteral("t-dl"));
        check(finishedOk(spy, &ok, &msg) && ok && readFile(dir + QStringLiteral("/d.bin")) == whole, QStringLiteral("the next download gives the right file"), msg);
        // (b) a kept part, the server answers 503 to the continuation: the part stays as it was
        const QByteArray whole2 = served.value(QStringLiteral("t-dl2--e.bin"));
        const QString dir2 = ai::modelDir(QStringLiteral("t-dl2"));
        QDir().mkpath(dir2);
        writeFile(dir2 + QStringLiteral("/e.bin.part"), whole2.left(150000));
        writeFile(dir2 + QStringLiteral("/e.bin.part.for"), (sha(whole2) + QLatin1Char('\n')).toLatin1());
        server.failFirst[QStringLiteral("t-dl2--e.bin")] = 1;
        spy.clear();
        dl.download(QStringLiteral("t-dl2"));
        check(finishedOk(spy, &ok, &msg) && !ok, QStringLiteral("the continuation fails with 503"), msg);
        check(QFileInfo(dir2 + QStringLiteral("/e.bin.part")).size() == 150000 && readFile(dir2 + QStringLiteral("/e.bin.part")) == whole2.left(150000),
              QStringLiteral("the kept part is as it was (MODELS-5 b)"), QString::number(QFileInfo(dir2 + QStringLiteral("/e.bin.part")).size()));
        server.log.clear();
        spy.clear();
        dl.download(QStringLiteral("t-dl2"));
        check(finishedOk(spy, &ok, &msg) && ok && readFile(dir2 + QStringLiteral("/e.bin")) == whole2, QStringLiteral("and the next try goes on from it"), msg);
        check(!server.log.isEmpty() && server.log.first().contains(QLatin1String("bytes=150000-")), QStringLiteral("(it asked for the rest)"), server.log.join(QLatin1Char('|')));
        // (c) a kept part that belongs to another file is not continued
        ai::removeModel(*ai::Catalog::builtIn().model(QStringLiteral("t-dl2")));
        QDir().mkpath(dir2);
        writeFile(dir2 + QStringLiteral("/e.bin.part"), whole2.left(150000));
        writeFile(dir2 + QStringLiteral("/e.bin.part.for"), QByteArray(64, '0') + "\n");
        server.log.clear();
        spy.clear();
        dl.download(QStringLiteral("t-dl2"));
        check(finishedOk(spy, &ok, &msg) && ok && readFile(dir2 + QStringLiteral("/e.bin")) == whole2 && !server.log.isEmpty() && !server.log.first().contains(QLatin1String("bytes=")),
              QStringLiteral("a part that belongs to another file is thrown away and the file comes whole (MODELS-5 c)"), server.log.join(QLatin1Char('|')) + msg);
        ai::removeModel(*ai::Catalog::builtIn().model(QStringLiteral("t-dl2")));
        ai::removeModel(*ai::Catalog::builtIn().model(QStringLiteral("t-dl")));
    }

    // ---------------------------------------------------------------- MODELS-6
    std::printf("---- the engine package is fetched into a private folder\n");
    {
        QTemporaryDir victimDir;
        const QString victim = victimDir.path() + QStringLiteral("/precious.txt");
        writeFile(victim, QByteArray("do not touch"));
        const QString planted = QDir::tempPath() + QStringLiteral("/quillbinder-engine-%1").arg(QCoreApplication::applicationPid());
        QDir().mkpath(planted);
        const bool linked = QFile::link(victim, planted + QLatin1Char('/') + ai::engineAsset(QStringLiteral("ai-engine")));
        server.files.insert(ai::engineAsset(QStringLiteral("ai-engine")), QByteArray("this is not a package"));
        const QStringList beforeDirs = QDir(QDir::tempPath()).entryList({QStringLiteral("quillbinder-engine-*")}, QDir::Dirs);
        QSignalSpy spy(&dl, &AiDownloads::finished);
        dl.installEngine(QStringLiteral("ai-engine"));
        bool ok = true;
        QString msg;
        check(finishedOk(spy, &ok, &msg) && !ok, QStringLiteral("(the package is not a package: the install fails)"), msg);
        check(linked && readFile(victim) == QByteArray("do not touch"), QStringLiteral("a link planted in the old, predictable folder is not followed (MODELS-6)"),
              QString::fromLatin1(readFile(victim)));
        check(QDir(QDir::tempPath()).entryList({QStringLiteral("quillbinder-engine-*")}, QDir::Dirs) == beforeDirs,
              QStringLiteral("the private folder is removed afterwards"));
        QDir(planted).removeRecursively();
    }

    // ---------------------------------------------------------------- MODELS-8
    std::printf("---- the window answers while a kept part is hashed\n");
    {
        const QByteArray whole = served.value(QStringLiteral("t-big--b.bin"));
        const QString dir = ai::modelDir(QStringLiteral("t-big"));
        QDir().mkpath(dir);
        writeFile(dir + QStringLiteral("/b.bin.part"), whole.left(36 << 20));
        writeFile(dir + QStringLiteral("/b.bin.part.for"), (sha(whole) + QLatin1Char('\n')).toLatin1());
        int ticks = 0;
        QTimer timer;
        timer.setInterval(2);
        QObject::connect(&timer, &QTimer::timeout, [&ticks] { ++ticks; });
        timer.start();
        QTest::qWait(20);
        const int before = ticks;
        QSignalSpy spy(&dl, &AiDownloads::finished);
        dl.download(QStringLiteral("t-big"));   // the 36 MB kept part is read for its SHA-256 in a thread of its own (MODELS-8)
        const bool hashing = dl.checking();      // (still under way when download() returns: nothing ran in this thread)
        QTest::qWait(30);
        const int during = (hashing ? 1 : 0) + (ticks - before > 0 ? 1 : 0);   // the window's timer ran while the thread read
        dl.cancel();
        finishedOk(spy);
        timer.stop();
        check(during == 2, QStringLiteral("download() returns while the kept part is read in a thread, and the window's timer runs (MODELS-8)"), QString::number(during));
        ai::removeModel(*ai::Catalog::builtIn().model(QStringLiteral("t-big")));
    }

    // ---------------------------------------------------------------- MODELS-9
    std::printf("---- a removal reaches everybody\n");
    {
        installByHand(QStringLiteral("t-dl"), served);
        AiModelWindow win({QStringLiteral("asr")});
        win.setConfirmRemove(false);
        win.show();
        win.selectModel(QStringLiteral("t-dl"));
        QTest::qWaitFor([&] { return win.rowText(QStringLiteral("t-dl"), 5) == QLatin1String("Downloaded"); }, 5000); // (405: waits for the state, at most 5 s)
        check(win.rowText(QStringLiteral("t-dl"), 5) == QLatin1String("Downloaded"), QStringLiteral("(the window shows the model as downloaded)"));
        AiModelWindow other({QStringLiteral("asr")});   // a second window of the same kinds (as another page's window)
        other.show();
        QSignalSpy spy(&dl, &AiDownloads::changed);
        win.removeSelected();
        check(spy.count() >= 1, QStringLiteral("removing a model is announced through AiDownloads::changed (MODELS-9)"), QString::number(spy.count()));
        check(other.rowText(QStringLiteral("t-dl"), 5) == QLatin1String("Not downloaded"), QStringLiteral("and another open window shows the new state"),
              other.rowText(QStringLiteral("t-dl"), 5));
    }

    // ---------------------------------------------------------------- MODELS-11
    std::printf("---- the engine line\n");
    {
        AiEngineBar bar(QStringLiteral("ai-engine"));
        bar.show();
        QSignalSpy spy(&dl, &AiDownloads::finished);
        dl.download(QStringLiteral("t-big"));   // another job runs: the buttons are off, and the line says why
        bar.refresh();
        auto *install = bar.findChild<QPushButton *>(QStringLiteral("aiInstallEngine"));
        check(install && !install->isEnabled() && bar.message().contains(QLatin1String("Another download is running")),
              QStringLiteral("while another download runs the buttons are off and the line says why (MODELS-11)"), bar.message());
        dl.cancel();
        finishedOk(spy);
        QTest::qWaitFor([&] { return install && install->isEnabled(); }, 5000); // (405: waits for the state, at most 5 s)
        check(install && install->isEnabled(), QStringLiteral("they come back when that download has ended"));
        // the engine's own download shows progress and Cancel
        server.files.insert(ai::engineAsset(QStringLiteral("ai-engine")), QByteArray("this is not a package"));
        bar.installEngine();
        auto *prog = bar.findChild<QProgressBar *>(QStringLiteral("aiEngineProgress"));
        auto *cancel = bar.findChild<QPushButton *>(QStringLiteral("aiEngineCancel"));
        check(prog && cancel && !prog->isHidden() && !cancel->isHidden(), QStringLiteral("while the engine comes in the line shows the progress and a Cancel button"));
        spy.clear();
        finishedOk(spy);
        QTest::qWaitFor([&] { return prog && prog->isHidden() && cancel->isHidden(); }, 5000); // (405: waits for the state, at most 5 s)
        check(prog && prog->isHidden() && cancel->isHidden(), QStringLiteral("and they go when it is done"));
        ai::removeModel(*ai::Catalog::builtIn().model(QStringLiteral("t-big")));
    }

    // ---------------------------------------------------------------- MODELS-7
    std::printf("---- the catalog's addresses\n");
    {
        const QByteArray json = readFile(QStringLiteral(QB_TEST_SOURCE_DIR "/resources/ai/models.json"));
        const ai::Catalog real = ai::Catalog::fromJson(json);
        int urls = 0;
        bool moving = false;
        for (const ai::CatalogModel &m : real.models)
            for (const ai::CatalogFile &f : m.files)
                if (!f.url.isEmpty()) {
                    ++urls;
                    moving = moving || f.url.contains(QLatin1String("/resolve/main/")) || f.url.contains(QLatin1String("/main/"));
                }
        check(urls >= 1 && !moving, QStringLiteral("no file comes from a moving branch address (MODELS-7)"), QString::number(urls));
        const ai::CatalogModel *w = real.model(QStringLiteral("whisper-large-v3-turbo-q8"));
        check(w && !w->files.isEmpty() && w->files.first().url.contains(QLatin1String("/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/")),
              QStringLiteral("Whisper's address names the commit of the models-6 release"), w && !w->files.isEmpty() ? w->files.first().url : QString());
    }

    // ---------------------------------------------------------------- READALOUD-1
    std::printf("---- the engine package's notices\n");
    {
        const QString root = QStringLiteral(QB_TEST_SOURCE_DIR);
        // (Android 0.109.0: the tablet's engine package, packaging/android/android-engines.sh)
        const QString stage = QString::fromUtf8(readFile(root + QStringLiteral("/packaging/android/android-engines.sh")));
        QStringList named;
        for (const QString &n : {QStringLiteral("miniaudio.txt"), QStringLiteral("llamafile-sgemm-MIT.txt")})
            if (stage.contains(QStringLiteral(": ") + n) || stage.contains(n + QStringLiteral(")")))
                named << n;
        check(named.size() == 2, QStringLiteral("(the README text names both files)"), named.join(QLatin1Char(',')));
        bool all = true;
        for (const QString &n : named)
            all = all && !readFile(root + QStringLiteral("/addons/ai-engine/licenses/") + n).isEmpty() && stage.contains(QStringLiteral("licenses/") + n);
        check(all, QStringLiteral("the files a README names exist in the source and android-engines.sh copies them (READALOUD-1)"));
        check(readFile(root + QStringLiteral("/addons/ai-engine/licenses/miniaudio.txt")).contains("MIT No Attribution")
                  && readFile(root + QStringLiteral("/addons/ai-engine/licenses/llamafile-sgemm-MIT.txt")).contains("Mozilla Foundation"),
              QStringLiteral("and they hold the notices"));
    }

    // ---------------------------------------------------------------- READALOUD-6
    std::printf("---- one big model, little free memory\n");
    {
        installByHand(QStringLiteral("qwen3-tts-1.7b-q8"), served);
        const ai::CatalogModel *m = ai::Catalog::builtIn().model(QStringLiteral("qwen3-tts-1.7b-q8"));
        readaloud::Settings s;
        s.language = QStringLiteral("en");
        s.device = QStringLiteral("cpu");
        sysmem::setFakeRam(sysmem::Figures{16 * GB, 1 * GB});   // 15 GB in use: the model's 5.8 GB are not free
        check(!readaloud::fitOf(*m, s.device, {}).fits, QStringLiteral("(the model does not fit the free memory now)"));
        check(readaloud::resolveModel(s, {}, true) == m, QStringLiteral("an installed model is chosen all the same: the load rule will say why it cannot load (READALOUD-6)"));
        sysmem::setFakeRam(sysmem::Figures{16 * GB, 12 * GB});
        modelmem::ModelMemory &mm = modelmem::ModelMemory::instance();
        const modelmem::Decision d = mm.requestLoad(QStringLiteral("read-aloud:qwen3-tts-1.7b-q8"), QStringLiteral("qwen3-tts-1.7b-q8"), qint64(5800) * 1024 * 1024, QStringLiteral("ram"), nullptr);
        mm.modelLoaded(QStringLiteral("read-aloud:qwen3-tts-1.7b-q8"));
        sysmem::setFakeRam(sysmem::Figures{16 * GB, 1 * GB});
        check(d.allowed && readaloud::fitOf(*m, s.device, {}).fits, QStringLiteral("a model this program has loaded counts as fitting although the system's free memory is small"));
        mm.modelUnloaded(QStringLiteral("read-aloud:qwen3-tts-1.7b-q8"));
        sysmem::setFakeRam(sysmem::Figures{16 * GB, 12 * GB});
        ai::removeModel(*m);
    }

    // ---------------------------------------------------------------- READALOUD-8
    std::printf("---- the pronunciation list's limits\n");
    {
        pronunciation::List list;
        for (int i = 0; i < 3000; ++i)
            list.append({QStringLiteral("w%1x").arg(i), QStringLiteral("spoken")});
        list.append({QString(101, QLatin1Char('a')), QStringLiteral("x")});
        list.append({QStringLiteral("shortword"), QString(201, QLatin1Char('b'))});
        const pronunciation::List n = pronunciation::normalized(list);
        bool dropped = true;
        for (const pronunciation::Entry &e : n)
            dropped = dropped && e.word.size() <= pronunciation::kMaxWord && e.spoken.size() <= pronunciation::kMaxSpoken;
        check(n.size() == pronunciation::kMaxEntries && dropped, QStringLiteral("at most 2,000 entries, a word of 100 and a respelling of 200 characters (READALOUD-8)"),
              QString::number(n.size()));
        QString text;
        for (int i = 0; i < 20000; ++i)
            text += QStringLiteral("w%1x and Hello, ").arg(i % 100);
        QElapsedTimer t;
        t.start();
        const QString out = pronunciation::apply(text, n);
        check(t.elapsed() < 4000 && out.startsWith(QLatin1String("spoken and Hello, ")),
              QStringLiteral("a list of 2,000 entries is applied to a long text in a moment, not in minutes"), QString::number(t.elapsed()));
        pronunciation::List one{{QStringLiteral("Ann"), QStringLiteral("Anne")}, {QStringLiteral("New York"), QStringLiteral("Noo York")}};
        check(pronunciation::apply(QStringLiteral("Anna and ann met in new york."), one) == QLatin1String("Anna and Anne met in Noo York."),
              QStringLiteral("(whole words, any case, a longer entry first: as before)"));
    }

    // ---------------------------------------------------------------- READALOUD-9
    std::printf("---- samples that are not numbers\n");
    {
        QVector<float> pcm(24000, 0.3f);
        for (int i = 0; i < pcm.size(); i += 97)
            pcm[i] = std::nanf("");
        pcm[10] = std::numeric_limits<float>::infinity();
        pcm[20] = 7.5f;
        const double level = readaloud::audio::speechLevel(pcm, 24000);   // (a NaN breaks the order that sorting needs)
        check(std::isfinite(level), QStringLiteral("the level of a sentence with NaN in it is a number (READALOUD-9)"), QString::number(level));
        const int changed = readaloud::audio::sanitize(pcm);
        bool clean = true;
        for (float v : pcm)
            clean = clean && std::isfinite(v) && v >= -1.0f && v <= 1.0f;
        check(changed > 200 && clean && pcm[10] == 0.0f && pcm[20] == 1.0f, QStringLiteral("non-numbers become 0 and the rest is held to -1 .. 1"), QString::number(changed));
        QVector<float> good(2400, 0.25f);
        check(readaloud::audio::sanitize(good) == 0 && good[5] == 0.25f, QStringLiteral("a sentence that is fine stays as it is"));
    }

    // ---------------------------------------------------------------- the engine choice on the page (package P9's engine)
    std::printf("---- the page's engine choice\n");
    {
        // (Automatic counts a small voice only when the AI engine is installed too, KOKORO-6: the fake engine stands in)
        qputenv("QB_AI_ENGINE_LIB", (QStringLiteral(QB_TEST_BUILD_DIR) + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI "")).toUtf8());
        installByHand(QStringLiteral("qwen3-tts-1.7b-q8"), served);
        installByHand(QStringLiteral("pocket-en"), served);
        for (const char *v : {"anna", "bella", "cora", "dan", "eric", "finn"}) {   // (installByHand knows a file by its asset: the six voices share one)
            QFile f(ai::modelDir(QStringLiteral("pocket-en")) + QStringLiteral("/voice-%1.safetensors").arg(QLatin1String(v)));
            if (f.open(QIODevice::WriteOnly))
                f.write(served.value(QStringLiteral("pocket-en--v")));
        }
        sysmem::setFakeRam(sysmem::Figures{16 * GB, 12 * GB});
        readaloud::Config::instance().set(readaloud::Settings::defaults(false));
        readaloud::Settings st = readaloud::Config::instance().get();
        st.language = QStringLiteral("en");
        st.device = QStringLiteral("cpu");
        st.engine = QStringLiteral("auto");
        readaloud::Config::instance().set(st);
        readaloud::rememberSpeed(QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("cpu"), 0.5);
        readaloud::rememberSpeed(QStringLiteral("pocket-en"), QStringLiteral("cpu"), 0.2);
        readaloud::ReadAloudPage page;
        page.resize(900, 1000);
        page.show();
        QTest::qWait(50);
        auto *form = page.findChild<AiModelForm *>();
        auto *reason = page.findChild<QLabel *>(QStringLiteral("raEngineReason"));
        auto *voice = page.findChild<QComboBox *>(QStringLiteral("raVoice"));
        auto *emotion = page.findChild<QSlider *>(QStringLiteral("raEmotion"));
        auto *lively = page.findChild<QSlider *>(QStringLiteral("raLively"));
        auto *same = page.findChild<QCheckBox *>(QStringLiteral("raSameReading"));
        check(form && form->rowVisible(AiModelForm::Row::Engine) && form->entries(AiModelForm::Row::Engine).value(0) == QLatin1String("Automatic")
                  && form->entries(AiModelForm::Row::Engine).size() == 3,
              QStringLiteral("the form's engine row offers Automatic and the two engines of the checks' catalog"), form ? form->entries(AiModelForm::Row::Engine).join(QLatin1Char('|')) : QString());
        check(reason && !reason->isHidden() && reason->text().contains(QLatin1String("Qwen3-TTS reads")), QStringLiteral("Automatic, a fast computer: the line says Qwen3-TTS reads"),
              reason ? reason->text() : QString());
        check(form && form->model() == QLatin1String("qwen3-tts-1.7b-q8"), QStringLiteral("... and the size row shows its model"), form ? form->model() : QString());
        check(voice && voice->count() == 6 && !emotion->parentWidget()->isHidden() && !lively->parentWidget()->isHidden() && !same->isHidden(),
              QStringLiteral("Qwen3-TTS: six voices and all controls"));
        // Qwen3-TTS chosen: the small voice's model is not in the lists
        form->choose(AiModelForm::Row::Engine, 1);
        QTest::qWaitFor([&] { return page.shown().engine == QLatin1String("qwen") && form->entries(AiModelForm::Row::Size).join(QLatin1Char('|')).contains(QLatin1String("qwen3")) && !form->entries(AiModelForm::Row::Size).join(QLatin1Char('|')).contains(QLatin1String("Pocket")); }, 5000); // (405: waits for the state, at most 5 s)
        check(page.shown().engine == QLatin1String("qwen") && form->entries(AiModelForm::Row::Size).join(QLatin1Char('|')).contains(QLatin1String("qwen3"))
                  && !form->entries(AiModelForm::Row::Size).join(QLatin1Char('|')).contains(QLatin1String("Pocket")),
              QStringLiteral("under Qwen3-TTS no small voice is listed"), form->entries(AiModelForm::Row::Size).join(QLatin1Char('|')));
        check(page.shown().model == QLatin1String("qwen3-tts-1.7b-q8"), QStringLiteral("... and the size shown is the writer's choice"), page.shown().model);
        // the small voice chosen
        form->choose(AiModelForm::Row::Engine, 2);
        QTest::qWaitFor([&] { return page.shown().engine == QLatin1String("pocket") && page.shown().model.isEmpty() && form->entries(AiModelForm::Row::Size).join(QLatin1Char('|')).contains(QLatin1String("Pocket")) && !form->entries(AiModelForm::Row::Size).join(QLatin1Char('|')).contains(QLatin1String("qwen3")); }, 5000); // (405: waits for the state, at most 5 s)
        check(page.shown().engine == QLatin1String("pocket") && page.shown().model.isEmpty() && form->entries(AiModelForm::Row::Size).join(QLatin1Char('|')).contains(QLatin1String("Pocket"))
                  && !form->entries(AiModelForm::Row::Size).join(QLatin1Char('|')).contains(QLatin1String("qwen3")),
              QStringLiteral("under Pocket TTS only its model is listed"), form->entries(AiModelForm::Row::Size).join(QLatin1Char('|')));
        check(reason->text().contains(QLatin1String("Pocket TTS reads because you chose it")), QStringLiteral("the line says why: you chose it"), reason->text());
        check(voice->count() == 6 && emotion->parentWidget()->isHidden() && !lively->parentWidget()->isHidden() && !same->isHidden(),
              QStringLiteral("with Pocket TTS: six voices, the liveliness and the fixed seed; emotion and expression are hidden"), QString::number(voice->count()));
        {
            // 0.103.0: the small voice is installed and its engine is not: the page does not say that the model is missing
            const QByteArray lib = qgetenv("QB_VOICE_ENGINE_LIB");
            const readaloud::Settings before = readaloud::Config::instance().get();
            readaloud::Settings pocket = before;
            pocket.engine = QStringLiteral("pocket");
            readaloud::Config::instance().set(pocket);
            readaloud::ReadAloudPage whole;
            QTest::qWaitFor([&] { return whole.findChild<QLabel *>(QStringLiteral("raState")) && whole.findChild<QLabel *>(QStringLiteral("raState"))->text().contains(QLatin1String("Ready")); }, 5000); // (405: waits for the state, at most 5 s)
            const auto *there = whole.findChild<QLabel *>(QStringLiteral("raState"));
            check(there && there->text().contains(QLatin1String("Ready")), QStringLiteral("(the small voice and its engine are here: the page says Ready)"), there ? there->text() : QString());
            qputenv("QB_VOICE_ENGINE_LIB", QByteArray("/nonexistent/" QB_TEST_QBVOICE ""));
            readaloud::ReadAloudPage other;
            QTest::qWaitFor([&] { return other.findChild<QLabel *>(QStringLiteral("raState")) && other.findChild<QLabel *>(QStringLiteral("raState"))->text().contains(QLatin1String("engine of the small voices")); }, 5000); // (405: waits for the state, at most 5 s)
            const auto *state = other.findChild<QLabel *>(QStringLiteral("raState"));
            check(state && state->text().contains(QLatin1String("engine of the small voices")),
                  QStringLiteral("a small voice without its engine: the page names the engine, not the model"), state ? state->text() : QString());
            qputenv("QB_VOICE_ENGINE_LIB", lib);
            readaloud::Config::instance().set(before);
        }
        // Automatic again, Qwen3-TTS measured slower than real time: the small voice reads, and the line says why
        readaloud::rememberSpeed(QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("cpu"), 3.0);
        form->choose(AiModelForm::Row::Engine, 0);
        QTest::qWaitFor([&] { return page.shown().engine == QLatin1String("auto") && reason->text().contains(QLatin1String("slower than real time")) && emotion->parentWidget()->isHidden() && form->model() == QLatin1String("pocket-en"); }, 5000); // (405: waits for the state, at most 5 s)
        check(page.shown().engine == QLatin1String("auto") && reason->text().contains(QLatin1String("slower than real time")) && emotion->parentWidget()->isHidden()
                  && form->model() == QLatin1String("pocket-en"),
              QStringLiteral("Automatic and Qwen3-TTS too slow: Pocket TTS reads, the line says why and the size row shows it"), reason->text());
        // no graphics card that holds Qwen3-TTS
        readaloud::rememberSpeed(QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("cpu"), 0.0);
        form->choose(AiModelForm::Row::Engine, 1);
        form->choose(AiModelForm::Row::Engine, 0);
        QTest::qWaitFor([&] { return reason->text().contains(QLatin1String("graphics card")) && emotion->parentWidget()->isHidden(); }, 5000); // (405: waits for the state, at most 5 s)
        check(reason->text().contains(QLatin1String("graphics card")) && emotion->parentWidget()->isHidden(),
              QStringLiteral("Automatic and no graphics card: Pocket TTS reads, and the line says that Qwen3-TTS needs one"), reason->text());
        // under Automatic the writer picks a model that is there: it is the choice from now on
        {
            const QStringList sizes = form->entries(AiModelForm::Row::Size);
            int at = -1;
            for (int i = 0; i < sizes.size(); ++i)
                if (sizes[i].contains(QLatin1String("qwen3")))
                    at = i;
            form->choose(AiModelForm::Row::Size, at);
            QTest::qWaitFor([&] { return at >= 0 && page.shown().engine == QLatin1String("qwen") && form->engineChoice() == QLatin1String("qwen3-tts") && reason->text().contains(QLatin1String("you chose")); }, 5000); // (405: waits for the state, at most 5 s)
            check(at >= 0 && page.shown().engine == QLatin1String("qwen") && form->engineChoice() == QLatin1String("qwen3-tts") && reason->text().contains(QLatin1String("you chose")),
                  QStringLiteral("Automatic, and another model picked in the size row: it is the writer's choice"), page.shown().engine + QLatin1Char(' ') + reason->text());
            form->choose(AiModelForm::Row::Engine, 0);
        }
        // the message line when the model could not be loaded during a reading
        readaloud::Controller ctl(nullptr, {});
        QSignalSpy spy(&ctl, &readaloud::Controller::message);
        emit readaloud::Session::shared().engineChanged(QStringLiteral("pocket-en"), QStringLiteral("memory"));
        check(spy.count() == 1 && spy.first().first().toString().contains(QLatin1String("Pocket TTS, English reads"))
                  && spy.first().first().toString().contains(QLatin1String("memory")),
              QStringLiteral("the message line names the voice that reads and why when another takes over"), spy.isEmpty() ? QString() : spy.first().first().toString());
        ai::removeModel(*ai::Catalog::builtIn().model(QStringLiteral("pocket-en")));
        ai::removeModel(*ai::Catalog::builtIn().model(QStringLiteral("qwen3-tts-1.7b-q8")));
    }

    std::printf("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
