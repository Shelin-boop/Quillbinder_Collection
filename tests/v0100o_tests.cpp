// 0.100.0, audit fixes of the AI models and downloads and of Read Aloud (findings MODELS-1 to MODELS-11, READALOUD-1 to READALOUD-9).
// Each block names the finding it checks; the checks fail without the fix.
//   xvfb-run -a ./qb_v0100o_tests /tmp/shots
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

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QProgressBar>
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
    addModel(QStringLiteral("t-qwen"), QStringLiteral("tts"), QStringLiteral("qwen3-tts"), {QStringLiteral("en")}, 5800, QStringLiteral("m.gguf"), pattern(4000, 1));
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
        check(linked && !ai::removeRemovedFile(root + QStringLiteral("/my-models")) && QFileInfo::exists(outside.path() + QStringLiteral("/keep.txt")),
              QStringLiteral("a linked folder is not offered and its target is untouched"));
        QFile::remove(root + QStringLiteral("/my-models"));
        QTemporaryDir target2;
        writeFile(target2.path() + QStringLiteral("/data.bin"), QByteArray(10, 'd'));
        const QString link2 = root + QStringLiteral("/linked-one");
        check(QFile::link(target2.path(), link2), QStringLiteral("(a link is made)"));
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
        QTest::qWait(30);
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
        const ai::CatalogModel *big = ai::Catalog::builtIn().model(QStringLiteral("t-qwen"));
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







    std::printf("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
