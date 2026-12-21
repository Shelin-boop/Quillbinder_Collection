// 0.100.0 (item 135, AU-08): the model menus (ui/AiModelForm.*), the download window (ui/AiModelWindow.*), the figures behind them
// (core/AiModelInfo.*) and downloads that go on where they stopped (ui/AiDownloads.*).
//
//  - The form lists every model of the catalog, downloaded or not (not downloaded ones say so), shows a menu only where the
//    function has a choice; choosing a model that is not downloaded opens the window, an installed one does not.
//  - The window: size on disk, memory, whether the model fits this computer (by the memory rule of ModelMemory), Download,
//    Remove, "All models..." (every function), the files of removed models with their sizes and their removal, the interface
//    for a list of those files from the core.
//  - Resume: a local HTTP server that does ranges, one that ignores them (200) and one that answers 416; a file in parts.
//  - The Options page General > AI Models has the button; the Handwriting install dialog has the menus.
//  - F1 (item 115): the system's own memory readers (ActivityManager on Android, /proc/meminfo on Linux), on every system.
// (xvfb-run -a ./qb_v0100f_tests /tmp/shots)
#include "AppInfo.h"
#include "core/AiCatalog.h"
#include "core/AiModelInfo.h"
#include "core/SystemMemory.h"
#include "ui/AiDownloads.h"
#include "ui/AiModelForm.h"
#include "ui/AiModelWindow.h"
#include "ui/AppSettings.h"
#include "ui/OptionsDialog.h"
#include "ui/Theme.h"
#include "ui/handwriting/OnnxRecognizer.h"
#include "ui/handwriting/Recognizer.h"

#include <QApplication>
#include <QPointer>
#include <QDialog>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QStyleFactory>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <cstdio>
#include <functional>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <psapi.h>
#endif

using namespace qb;

static int failures = 0;
static QString outDir;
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
static void shot(QWidget *w, const QString &name)
{
    if (w && !outDir.isEmpty())
        w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png"));
}
static bool waitFor(const std::function<bool()> &done, int ms = 20000)
{
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < ms)
        QTest::qWait(10);
    return done();
}
static const qint64 MB = 1024 * 1024;

static QString sha(const QByteArray &d) { return QString::fromLatin1(QCryptographicHash::hash(d, QCryptographicHash::Sha256).toHex()); }
static QByteArray pattern(int size, int seed)
{
    QByteArray b(size, 0);
    for (int i = 0; i < size; ++i)
        b[i] = char((i * 31 + seed + (i >> 8)) & 0xff);
    return b;
}
static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static bool writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

// ------------------------------------------------------------------ a small HTTP server for the downloads

class Server : public QTcpServer
{
public:
    enum Mode { Ranges, IgnoreRanges, Answer416 };
    QMap<QString, QByteArray> files;
    Mode mode = Ranges;
    QString stallPath;          // a request (without a Range) for this path sends stallAt bytes and then stops sending
    qint64 stallAt = 0;
    struct Request {
        QString path, range;
        qint64 sent = 0;
        int status = 0;
    };
    QList<Request> requests;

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
        Request r;
        r.path = path;
        r.range = range;
        const QByteArray data = files.value(path.mid(1));
        auto reply = [&](int status, const QByteArray &head, const QByteArray &body, bool stall) {
            QByteArray out = "HTTP/1.1 " + QByteArray::number(status) + (status == 206 ? " Partial Content" : status == 416 ? " Range Not Satisfiable" : " OK")
                             + "\r\n" + head + "Content-Length: " + QByteArray::number(stall ? body.size() + 1000000 : body.size())
                             + "\r\nConnection: close\r\n\r\n";
            r.status = status;
            r.sent = body.size();
            s->write(out + body);
            s->flush();
            if (!stall)
                s->disconnectFromHost();
        };
        if (data.isEmpty()) {
            reply(404, QByteArray(), QByteArray(), false);
        } else if (!range.isEmpty() && mode == Answer416) {
            reply(416, "Content-Range: bytes */" + QByteArray::number(data.size()) + "\r\n", QByteArray(), false);
        } else if (!range.isEmpty() && mode == Ranges) {
            const qint64 from = range.mid(range.indexOf(QLatin1Char('=')) + 1).section(QLatin1Char('-'), 0, 0).toLongLong();
            reply(206, "Content-Range: bytes " + QByteArray::number(from) + "-" + QByteArray::number(data.size() - 1) + "/"
                           + QByteArray::number(data.size()) + "\r\n", data.mid(from), false);
        } else if (path == stallPath && stallAt > 0 && range.isEmpty()) {
            reply(200, QByteArray(), data.left(stallAt), true);   // announces more than it sends: the connection stalls
        } else {
            reply(200, QByteArray(), data, false);
        }
        requests << r;
    }
};

// ------------------------------------------------------------------ the checks' catalog

static QJsonObject fileEntry(const QString &name, const QString &asset, const QByteArray &data)
{
    return QJsonObject{{"name", name}, {"asset", asset}, {"size", double(data.size())}, {"sha256", sha(data)}};
}

static QJsonObject model(const QString &id, const QString &title, const QString &kind, const QString &engine, const QStringList &langs,
                         int sizeMB, int memoryMB, const QJsonArray &files, const QString &mainFile)
{
    QJsonArray l;
    for (const QString &c : langs)
        l << c;
    return QJsonObject{{"id", id}, {"title", title}, {"summary", "A model of the checks."}, {"kinds", QJsonArray{kind}},
                       {"engine", engine}, {"languages", l}, {"license", "Apache-2.0"}, {"nonCommercial", false},
                       {"sizeMB", sizeMB}, {"memoryMB", memoryMB}, {"model", mainFile}, {"files", files}};
}

static Server *g_server = nullptr;
static QMap<QString, QByteArray> g_data;
static QByteArray blob(const QString &asset, int size, int seed)
{
    const QByteArray b = pattern(size, seed);
    g_data.insert(asset, b);
    return b;
}

static QString modelFileOf(const QString &id, const QString &name) { return ai::modelDir(id) + QLatin1Char('/') + name; }

// puts a model's files on the disk as a finished download does (no network)
static void installByHand(const QString &id)
{
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(id);
    if (!m)
        return;
    for (const ai::CatalogFile &f : m->files)
        writeFile(modelFileOf(id, f.name), g_data.value(f.asset.isEmpty() ? f.name : f.asset).left(int(f.size)));
    writeFile(ai::modelDir(id) + QStringLiteral("/.checked"), "checked\n");
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_DATA_DIR", (home.path() + QLatin1String("/appdata")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    const QString work = home.path() + QStringLiteral("/work");
    QDir().mkpath(work);
    QLocale::setDefault(QLocale::c());

    // the catalog: two engines of Read Aloud (one with two languages and two sizes, one of 20 GB), a transcription model,
    // the handwriting line model with a word list, and three models for the downloads
    QJsonArray models;
    auto add = [&](const QString &id, const QString &title, const QString &kind, const QString &engine, const QStringList &langs, int memoryMB,
                   const QList<QPair<QString, int>> &fileSizes, int seed) {
        QJsonArray files;
        QString first;
        for (const auto &f : fileSizes) {
            const QString asset = id + QStringLiteral("--") + f.first;
            files << fileEntry(f.first, asset, blob(asset, f.second, seed));
            if (first.isEmpty())
                first = f.first;
        }
        models << model(id, title, kind, engine, langs, int((fileSizes.first().second + MB - 1) / MB), memoryMB, files, first);
    };
    add(QStringLiteral("t-pocket-en"), QStringLiteral("Small Voice, English"), QStringLiteral("tts"), QStringLiteral("pocket-tts"),
        {QStringLiteral("en")}, 600, {{QStringLiteral("m.gguf"), 300000}, {QStringLiteral("x.gguf"), 20000}}, 1);
    add(QStringLiteral("t-qwen-small"), QStringLiteral("Big Voice 0.6B"), QStringLiteral("tts"), QStringLiteral("qwen3-tts"),
        {QStringLiteral("en"), QStringLiteral("de")}, 4200, {{QStringLiteral("m.gguf"), 50000}}, 2);
    add(QStringLiteral("t-qwen-large"), QStringLiteral("Big Voice 1.7B"), QStringLiteral("tts"), QStringLiteral("qwen3-tts"),
        {QStringLiteral("en"), QStringLiteral("de")}, 20000, {{QStringLiteral("m.gguf"), 60000}}, 3);
    add(QStringLiteral("t-whisper"), QStringLiteral("Listener"), QStringLiteral("asr"), QStringLiteral("whisper"), {QStringLiteral("*")}, 1500,
        {{QStringLiteral("m.bin"), 40000}}, 4);
    add(QStringLiteral("t-hand"), QStringLiteral("Hand Line Model"), QStringLiteral("handwriting"), QStringLiteral("onnx"),
        {QStringLiteral("en"), QStringLiteral("de")}, 150, {{QStringLiteral("m.onnx"), 30000}}, 5);
    add(QStringLiteral("t-words-en"), QStringLiteral("Word list, English"), QStringLiteral("wordlist"), QString(), {QStringLiteral("en")}, 40,
        {{QStringLiteral("w.tsv"), 10000}}, 6);
    add(QStringLiteral("t-words-de"), QStringLiteral("Word list, German"), QStringLiteral("wordlist"), QString(), {QStringLiteral("de")}, 40,
        {{QStringLiteral("w.tsv"), 10000}}, 7);
    // downloads: one file; one file the server ignores ranges for; one in two parts
    add(QStringLiteral("t-resume"), QStringLiteral("Resume Model"), QStringLiteral("asr"), QStringLiteral("whisper"), {QStringLiteral("*")}, 100,
        {{QStringLiteral("r.bin"), 600000}}, 8);
    add(QStringLiteral("t-resume2"), QStringLiteral("Resume Model Two"), QStringLiteral("asr"), QStringLiteral("whisper"), {QStringLiteral("*")}, 100,
        {{QStringLiteral("r.bin"), 600000}}, 9);
    add(QStringLiteral("t-resume3"), QStringLiteral("Resume Model Three"), QStringLiteral("asr"), QStringLiteral("whisper"), {QStringLiteral("*")}, 100,
        {{QStringLiteral("r.bin"), 600000}}, 10);
    {   // a file in two parts
        const QByteArray p1 = blob(QStringLiteral("t-parts--big.bin.part1"), 300000, 11), p2 = blob(QStringLiteral("t-parts--big.bin.part2"), 250000, 12);
        const QByteArray whole = p1 + p2;
        QJsonArray parts;
        parts << QJsonObject{{"asset", "t-parts--big.bin.part1"}, {"size", double(p1.size())}, {"sha256", sha(p1)}}
              << QJsonObject{{"asset", "t-parts--big.bin.part2"}, {"size", double(p2.size())}, {"sha256", sha(p2)}};
        g_data.insert(QStringLiteral("t-parts--whole"), whole);
        QJsonObject f{{"name", "big.bin"}, {"size", double(whole.size())}, {"sha256", sha(whole)}, {"parts", parts}};
        models << model(QStringLiteral("t-parts"), QStringLiteral("Parts Model"), QStringLiteral("asr"), QStringLiteral("whisper"), {QStringLiteral("*")}, 1, 100,
                        QJsonArray{f}, QStringLiteral("big.bin"));
    }
    const QString catalogFile = work + QStringLiteral("/catalog.json");
    writeFile(catalogFile, QJsonDocument(QJsonObject{{"format", 1}, {"release", "models-t"}, {"models", models}}).toJson());
    qputenv("QB_AI_CATALOG", catalogFile.toUtf8());

    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100fTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100fTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    if (!outDir.isEmpty())
        QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.save();
    theme::apply();

    // ---- F1 (item 115): the system's own memory readers, before the figures are injected for the windows below (this suite
    // runs on the emulated tablets too: there ActivityManager.MemoryInfo is read through JNI)
    {
        sysmem::clearFakeRam();
        const sysmem::Figures real = sysmem::ram();
        check(real.valid() && real.total > 100 * MB && real.available > 0,
              QStringLiteral("115: the system's memory reader gives the total and the available memory"),
              QStringLiteral("%1 / %2 MB").arg(real.total / MB).arg(real.available / MB));
#ifdef Q_OS_WIN
        // Independent of the production GlobalMemoryStatusEx call.
        PERFORMANCE_INFORMATION perf{};
        const bool read = GetPerformanceInfo(&perf, sizeof(perf));
        const qint64 kernelTotal = qint64(perf.PhysicalTotal) * qint64(perf.PageSize);
        check(read && kernelTotal > 0 && qAbs(real.total - kernelTotal) <= kernelTotal / 10,
              QStringLiteral("115: total RAM agrees with Windows physical page counts within 10 %"),
              QStringLiteral("%1 / %2 MB").arg(real.total / MB).arg(kernelTotal / MB));
#else
        // the reader against the kernel's own figure, where an app may read it (/proc/meminfo; Android, Linux)
        QFile meminfo(QStringLiteral("/proc/meminfo"));
        qint64 kernelTotal = 0;
        if (meminfo.open(QIODevice::ReadOnly)) {
            for (const QByteArray &line : meminfo.readAll().split('\n'))
                if (line.startsWith("MemTotal:"))
                    kernelTotal = line.mid(9).trimmed().split(' ').value(0).toLongLong() * 1024;
        }
        if (kernelTotal > 0)
            check(qAbs(real.total - kernelTotal) <= kernelTotal / 10,
                  QStringLiteral("... its total is the kernel's (/proc/meminfo, within 10 %)"),
                  QStringLiteral("%1 / %2 MB").arg(real.total / MB).arg(kernelTotal / MB));
        else
            std::printf("SKIP  /proc/meminfo cannot be read here\n");
#endif
        // a second reading a moment later: the figures are read at each call, not kept
        const sysmem::Figures again = sysmem::ram();
        check(again.valid() && again.total == real.total, QStringLiteral("... and reads them again at each call"),
              QStringLiteral("%1 / %2 MB").arg(again.total / MB).arg(again.available / MB));
        sysmem::LowMemoryMonitor mon;
        const bool watching = mon.start();
#ifdef Q_OS_ANDROID
        check(!watching && mon.method().isEmpty(), QStringLiteral("... Android: no low-memory signal to watch (the figures are read before each load)"),
              mon.method());
#elif defined(Q_OS_WIN)
        check(watching && mon.method() == QLatin1String("notification"), QStringLiteral("... Windows: the low-memory notification is watched"), mon.method());
#else
        check(!watching || mon.method() == QLatin1String("psi"), QStringLiteral("... Linux: the pressure trigger, where the system allows one"), mon.method());
#endif
        bool signalled = false;
        QObject::connect(&mon, &sysmem::LowMemoryMonitor::lowMemory, [&signalled] { signalled = true; });
        mon.injectLowMemory();
        check(signalled, QStringLiteral("... and a signal given from outside (Android's trim signal) arrives"));
        mon.stop();
    }
    sysmem::setFakeRam(sysmem::Figures{16 * 1024 * MB, 12 * 1024 * MB});

    Server server;
    g_server = &server;
    server.files = g_data;
    server.listen(QHostAddress::LocalHost);
    qputenv("QB_AI_MODEL_SOURCE", QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort()).toUtf8());

    // ---------------------------------------------------------------- the release of this system's parts
    // (the engines and dictionaries of each system are in its own release: release.yml, release-windows.yml and
    // release-android.yml name their tags so; a tablet's must end in -android, its engine files in -android-<processor>)
    {
        const QString label = QStringLiteral(QB_APP_VERSION_LABEL);
#if defined(Q_OS_ANDROID)
        const QString want = QStringLiteral("v" QB_APP_VERSION "-android") + (label.isEmpty() ? QString() : QLatin1Char('-') + label);
#if defined(Q_PROCESSOR_X86_64)
        const QString asset = QStringLiteral("ai-engine-android-x86_64.qbpkg");
#else
        const QString asset = QStringLiteral("ai-engine-android-arm64.qbpkg");
#endif
        const QString dict = QStringLiteral("dictionary-fr-android.qbpkg");
#elif defined(Q_OS_WIN)
        const QString want = QStringLiteral("v" QB_APP_VERSION "-windows") + (label.isEmpty() ? QString() : QLatin1Char('-') + label);
        const QString asset = QStringLiteral("ai-engine-windows.qbpkg");
        const QString dict = QStringLiteral("dictionary-fr.qbpkg");
#else
        const QString want = QStringLiteral("v" QB_APP_VERSION) + (label.isEmpty() ? QString() : QLatin1Char('-') + label);
        const QString asset = QStringLiteral("ai-engine.qbpkg");
        const QString dict = QStringLiteral("dictionary-fr.qbpkg");
#endif
        const QByteArray source = qgetenv("QB_AI_ENGINE_SOURCE");
        qunsetenv("QB_AI_ENGINE_SOURCE");
        const QString address = ai::engineAddress(ai::aiEngineId());
        if (!source.isEmpty())
            qputenv("QB_AI_ENGINE_SOURCE", source);
        check(ai::releaseTag() == want && address == QStringLiteral(QB_APP_HOMEPAGE "/releases/download/") + want + QLatin1Char('/') + asset
                  && ai::engineAsset(QStringLiteral("dictionary-fr")) == dict,
              QStringLiteral("this system's engines and dictionaries come from its own release (the release workflow's tag)"), address);
    }

    // ---------------------------------------------------------------- the figures
    std::printf("---- fits this computer, sizes\n");
    {
        const ai::Catalog &cat = ai::Catalog::builtIn();
        check(cat.models.size() == 11, QStringLiteral("(the checks' catalog is read)"), QString::number(cat.models.size()));
        const ai::CatalogModel &smallModel = *cat.model(QStringLiteral("t-qwen-small")), &large = *cat.model(QStringLiteral("t-qwen-large"));
        check(ai::fitsThisComputer(smallModel).kind == ai::Fit::Fits, QStringLiteral("4.2 GB on 16 GB with 12 GB free: fits"), ai::fitsThisComputer(smallModel).text);
        check(ai::fitsThisComputer(large).kind == ai::Fit::TooLarge && ai::fitsThisComputer(large).text.contains(QLatin1String("Does not fit")),
              QStringLiteral("a model of 20 GB on 16 GB (over the 80 % line) does not fit, and the text says so"), ai::fitsThisComputer(large).text);
        sysmem::setFakeRam(sysmem::Figures{16 * 1024 * MB, 2 * 1024 * MB});
        check(ai::fitsThisComputer(smallModel).kind == ai::Fit::FitsAfterUnload, QStringLiteral("the same model with 14 of 16 GB in use: fits after others make room"),
              ai::fitsThisComputer(smallModel).text);
        sysmem::setFakeRam(sysmem::Figures{});
        check(ai::fitsThisComputer(smallModel).kind == ai::Fit::Unknown, QStringLiteral("memory not known: the answer is \"not known\""));
        sysmem::setFakeRam(sysmem::Figures{16 * 1024 * MB, 12 * 1024 * MB});
        installByHand(QStringLiteral("t-whisper"));
        const ai::CatalogModel &w = *cat.model(QStringLiteral("t-whisper"));
        check(ai::isInstalled(w) && ai::sizeOnDisk(w) >= 40000 && ai::sizeOnDisk(w) < 40000 + 4096, QStringLiteral("the size on disk is read from the model's folder"),
              QString::number(ai::sizeOnDisk(w)));
        ai::removeModel(w);
    }

    // ---------------------------------------------------------------- the form
    std::printf("---- the model menus\n");
    {
        QWidget page;
        page.setObjectName(QStringLiteral("testPage"));
        auto *lay = new QVBoxLayout(&page);
        auto *form = new AiModelForm({QStringLiteral("tts")}, &page);
        lay->addWidget(form);
        page.resize(520, 260);
        page.show();
        QTest::qWaitFor([&] { return form->rowVisible(AiModelForm::Row::Engine) && form->entries(AiModelForm::Row::Engine).size() == 2; }, 5000); // (405: waits for the state, at most 5 s)
        check(form->rowVisible(AiModelForm::Row::Engine) && form->entries(AiModelForm::Row::Engine).size() == 2,
              QStringLiteral("two engines: the engine menu is shown"), form->entries(AiModelForm::Row::Engine).join(QLatin1Char('|')));
        // walk every entry of the three menus: every model of the kind is reachable
        QSet<QString> reached;
        for (int e = 0; e < form->entries(AiModelForm::Row::Engine).size(); ++e) {
            form->choose(AiModelForm::Row::Engine, e);
            for (int l = 0; l < form->entries(AiModelForm::Row::Language).size(); ++l) {
                form->choose(AiModelForm::Row::Language, l);
                for (int s = 0; s < form->entries(AiModelForm::Row::Size).size(); ++s) {
                    form->choose(AiModelForm::Row::Size, s);
                    reached << form->model();
                }
            }
        }
        for (QWidget *w : QApplication::topLevelWidgets())
            if (w->objectName() == QLatin1String("aiModelWindow"))
                w->close();
        QSet<QString> want;
        for (const ai::CatalogModel &m : ai::Catalog::builtIn().ofKinds({QStringLiteral("tts")}))
            want << m.id;
        check(reached == want, QStringLiteral("the menus list every model of the catalog's kind, downloaded or not"),
              QStringList(reached.values()).join(QLatin1Char(',')) + QStringLiteral(" / ") + QStringList(want.values()).join(QLatin1Char(',')));
        form->setModel(QStringLiteral("t-pocket-en"));
        check(!form->rowVisible(AiModelForm::Row::Language) && !form->rowVisible(AiModelForm::Row::Size) == true
                  || form->model() == QLatin1String("t-pocket-en"),
              QStringLiteral("(the form stands on the small voice)"));
        check(form->entries(AiModelForm::Row::Engine).value(0).contains(QLatin1String("not downloaded")),
              QStringLiteral("what is not downloaded is marked in the menus"), form->entries(AiModelForm::Row::Engine).join(QLatin1Char('|')));
        check(!form->rowVisible(AiModelForm::Row::Language) && !form->rowVisible(AiModelForm::Row::Size),
              QStringLiteral("a function with one language and one size shows neither menu"));
        form->setModel(QStringLiteral("t-qwen-small"));
        check(form->rowVisible(AiModelForm::Row::Language) && form->rowVisible(AiModelForm::Row::Size)
                  && form->entries(AiModelForm::Row::Size).size() == 2,
              QStringLiteral("two languages and two sizes: both menus are shown"), form->entries(AiModelForm::Row::Size).join(QLatin1Char('|')));
        shot(&page, QStringLiteral("form-tts"));

        // choosing a model that is not downloaded opens the window with that model; an installed one does not
        auto windowShown = [] {
            for (QWidget *w : QApplication::topLevelWidgets())
                if (w->objectName() == QLatin1String("aiModelWindow") && w->isVisible())
                    return qobject_cast<AiModelWindow *>(w);
            return static_cast<AiModelWindow *>(nullptr);
        };
        QStringList chosen, missing;
        QObject::connect(form, &AiModelForm::modelChosen, [&](const QString &id) { chosen << id; });
        QObject::connect(form, &AiModelForm::missingModelChosen, [&](const QString &id) { missing << id; });
        form->setModel(QStringLiteral("t-qwen-small"));
        form->choose(AiModelForm::Row::Size, 1);   // the 20 GB one (sorted by memory)
        AiModelWindow *win = windowShown();
        check(win && win->selectedModel() == QLatin1String("t-qwen-large") && missing == QStringList({QStringLiteral("t-qwen-large")}),
              QStringLiteral("choosing a model that is not downloaded opens the download window on that model"),
              win ? win->selectedModel() : QStringLiteral("no window"));
        if (win) {
            shot(win, QStringLiteral("window-tts"));
            win->close();
        }
        QTest::qWait(30);
        installByHand(QStringLiteral("t-qwen-small"));
        form->refresh();
        check(!form->entries(AiModelForm::Row::Size).value(0).contains(QLatin1String("not downloaded"))
                  && form->entries(AiModelForm::Row::Size).value(1).contains(QLatin1String("not downloaded")),
              QStringLiteral("after the download the entry loses its mark (the state is read again)"), form->entries(AiModelForm::Row::Size).join(QLatin1Char('|')));
        missing.clear();
        form->choose(AiModelForm::Row::Size, 0);
        check(chosen.last() == QLatin1String("t-qwen-small") && missing.isEmpty() && !windowShown(),
              QStringLiteral("choosing a downloaded model opens no window"));
        check(form->stateText().contains(QLatin1String("downloaded")) && form->stateText().contains(QLatin1String("Fits")),
              QStringLiteral("the line under the menus tells the state and whether the model fits"), form->stateText());

        // the button "All Models..." opens the window with every function
        auto *all = form->findChild<QPushButton *>(QStringLiteral("aiFormAll"));
        if (all)
            all->click();
        win = windowShown();
        QStringList ids = win ? win->modelIds() : QStringList();
        check(win && win->kinds().isEmpty() && ids.size() == ai::Catalog::builtIn().models.size(),
              QStringLiteral("\"All Models...\" opens the window with the models of all functions"), QString::number(ids.size()));
        if (win) {
            shot(win, QStringLiteral("window-all"));
            win->close();
        }
        ai::removeModel(*ai::Catalog::builtIn().model(QStringLiteral("t-qwen-small")));
    }

    // ---------------------------------------------------------------- the window: fits, remove, download
    std::printf("---- the download window\n");
    {
        AiModelWindow win({});
        win.setConfirmRemove(false);
        win.show();
        QTest::qWaitFor([&] { return win.rowText(QStringLiteral("t-qwen-small"), 4) == QLatin1String("Fits") && win.rowText(QStringLiteral("t-qwen-large"), 4) == QLatin1String("Does not fit"); }, 5000); // (405: waits for the state, at most 5 s)
        check(win.rowText(QStringLiteral("t-qwen-small"), 4) == QLatin1String("Fits")
                  && win.rowText(QStringLiteral("t-qwen-large"), 4) == QLatin1String("Does not fit"),
              QStringLiteral("the window tells per model whether it fits this computer"),
              win.rowText(QStringLiteral("t-qwen-small"), 4) + QLatin1Char('/') + win.rowText(QStringLiteral("t-qwen-large"), 4));
        check(win.rowText(QStringLiteral("t-qwen-small"), 3) == QLatin1String("4,200 MB") || win.rowText(QStringLiteral("t-qwen-small"), 3).contains(QLatin1String("4")),
              QStringLiteral("the memory a model needs is shown"), win.rowText(QStringLiteral("t-qwen-small"), 3));
        check(win.rowText(QStringLiteral("t-whisper"), 5) == QLatin1String("Not downloaded"), QStringLiteral("the state: not downloaded"),
              win.rowText(QStringLiteral("t-whisper"), 5));
        auto *dl = win.findChild<QPushButton *>(QStringLiteral("aiWindowDownload"));
        auto *rm = win.findChild<QPushButton *>(QStringLiteral("aiWindowRemove"));
        win.selectModel(QStringLiteral("t-qwen-large"));
        check(dl && !dl->isEnabled(), QStringLiteral("a model that does not fit cannot be downloaded"));
        // Download through the button
        win.selectModel(QStringLiteral("t-whisper"));
        check(dl && dl->isEnabled() && rm && !rm->isEnabled(), QStringLiteral("a model that is not downloaded: Download is on, Remove is off"));
        dl->click();
        check(waitFor([&] { return ai::isInstalled(*ai::Catalog::builtIn().model(QStringLiteral("t-whisper"))); }),
              QStringLiteral("Download fetches the model (a local server), checked against size and SHA-256"), win.message());
        waitFor([&] { return !win.isBusy(); });
        check(win.rowText(QStringLiteral("t-whisper"), 5) == QLatin1String("Downloaded") && rm->isEnabled() && !dl->isEnabled(),
              QStringLiteral("then the state is \"Downloaded\", Remove is on"), win.rowText(QStringLiteral("t-whisper"), 5));
        shot(&win, QStringLiteral("window-after-download"));
        rm->click();
        check(!ai::isInstalled(*ai::Catalog::builtIn().model(QStringLiteral("t-whisper"))) && !QFileInfo::exists(ai::modelDir(QStringLiteral("t-whisper"))),
              QStringLiteral("Remove deletes the model's folder"));
        check(win.rowText(QStringLiteral("t-whisper"), 5) == QLatin1String("Not downloaded"), QStringLiteral("and the state goes back"));
    }

    // ---------------------------------------------------------------- the files of removed models
    std::printf("---- the files of removed models\n");
    {
        writeFile(ai::modelsRoot() + QStringLiteral("/old-voice-model/a.gguf"), QByteArray(123456, 'x'));
        writeFile(ai::modelsRoot() + QStringLiteral("/old-voice-model/sub/b.bin"), QByteArray(1000, 'y'));
        writeFile(ai::modelsRoot() + QStringLiteral("/old-other/c.bin"), QByteArray(5000, 'z'));
        installByHand(QStringLiteral("t-hand"));   // a catalog model's folder is not a leftover
        const QList<ai::RemovedFile> left = ai::removedModelFiles();
        qint64 oldSize = 0;
        QStringList names;
        for (const ai::RemovedFile &r : left) {
            names << r.label;
            if (r.label == QLatin1String("old-voice-model"))
                oldSize = r.size;
        }
        names.sort();
        check(names == QStringList({QStringLiteral("old-other"), QStringLiteral("old-voice-model")}) && oldSize == 124456,
              QStringLiteral("folders of models that are not in the catalog are offered with their size; a catalog model's folder is not"),
              names.join(QLatin1Char(',')) + QLatin1Char(' ') + QString::number(oldSize));
        AiModelWindow win({QStringLiteral("handwriting")});
        win.setConfirmRemove(false);   // (the question before removing leftovers is checked by qb_v0100o_tests)
        win.show();
        QTest::qWaitFor([&] { return win.leftoverCount() == 2; }, 5000); // (405: waits for the state, at most 5 s)
        check(win.leftoverCount() == 2, QStringLiteral("the window lists them"), QString::number(win.leftoverCount()));
        auto *box = win.findChild<QWidget *>(QStringLiteral("aiWindowLeftovers"));
        check(box && !box->isHidden(), QStringLiteral("the part \"Files of removed models\" is shown"));
        shot(&win, QStringLiteral("window-leftovers"));
        QString why;
        check(!ai::removeRemovedFile(ai::modelDir(QStringLiteral("t-hand")), &why) && QFileInfo::exists(ai::modelDir(QStringLiteral("t-hand"))),
              QStringLiteral("a folder that is not in the list is never removed"), why);
        auto *btn = win.findChild<QPushButton *>(QStringLiteral("aiWindowRemoveLeftovers"));
        if (btn)
            btn->click();
        check(win.leftoverCount() == 0 && !QFileInfo::exists(ai::modelsRoot() + QStringLiteral("/old-voice-model"))
                  && !QFileInfo::exists(ai::modelsRoot() + QStringLiteral("/old-other")) && ai::isInstalled(*ai::Catalog::builtIn().model(QStringLiteral("t-hand"))),
              QStringLiteral("\"Remove These Files\" removes them and leaves the installed models"));
        check(win.findChild<QWidget *>(QStringLiteral("aiWindowLeftovers"))->isHidden(), QStringLiteral("with nothing left the part is hidden"));
        ai::removeModel(*ai::Catalog::builtIn().model(QStringLiteral("t-hand")));

        // the interface for the list of the core: its list is used
        QTemporaryDir other;
        writeFile(other.path() + QStringLiteral("/old-transcription.bin"), QByteArray(777, 'q'));
        ai::setRemovedFilesProvider([&other] {
            ai::RemovedFile r;
            r.path = other.path() + QStringLiteral("/old-transcription.bin");
            r.size = 777;
            r.label = QStringLiteral("old-transcription.bin");
            return QList<ai::RemovedFile>{r};
        });
        AiModelWindow win2({});
        win2.setConfirmRemove(false);
        win2.show();
        check(win2.leftoverCount() == 1 && win2.findChild<QTreeWidget *>(QStringLiteral("aiWindowLeftoverList"))->topLevelItem(0)->text(1) == QLatin1String("1 MB"),
              QStringLiteral("a list handed in through the interface (path and size) is what the window offers"));
        win2.removeLeftovers();
        check(!QFileInfo::exists(other.path() + QStringLiteral("/old-transcription.bin")),
              QStringLiteral("and it is removed from where it is"));
        ai::setRemovedFilesProvider({});
    }

    // ---------------------------------------------------------------- resume
    std::printf("---- downloads that go on\n");
    {
        AiDownloads &d = AiDownloads::instance();
        bool finished = false, ok = false;
        QString message;
        QObject::connect(&d, &AiDownloads::finished, [&](const QString &, bool o, const QString &m) { finished = true; ok = o; message = m; });
        auto begin = [&](const QString &id) { finished = false; ok = false; message.clear(); server.requests.clear(); d.download(id); };
        auto partSize = [](const QString &id, const QString &name) { return QFileInfo(modelFileOf(id, name) + QStringLiteral(".part")).size(); };

        // a server that does ranges
        server.mode = Server::Ranges;
        server.stallPath = QStringLiteral("/t-resume--r.bin");
        server.stallAt = 200000;
        qint64 progressed = 0;
        auto conn = QObject::connect(&d, &AiDownloads::progress, [&](const QString &, qint64 done, qint64) { progressed = done; });
        begin(QStringLiteral("t-resume"));
        waitFor([&] { return progressed >= 150000; });
        d.cancel();
        check(waitFor([&] { return finished; }) && !ok, QStringLiteral("a download that is stopped ends with a message"), message);
        const qint64 kept = partSize(QStringLiteral("t-resume"), QStringLiteral("r.bin"));
        check(kept >= 150000 && kept < 600000, QStringLiteral("what was fetched is kept (the .part file)"), QString::number(kept));
        server.stallAt = 0;
        begin(QStringLiteral("t-resume"));
        check(waitFor([&] { return finished; }) && ok, QStringLiteral("the next download finishes"), message);
        const Server::Request rq = server.requests.value(0);
        check(rq.range == QStringLiteral("bytes=%1-").arg(kept) && rq.status == 206 && rq.sent == 600000 - kept,
              QStringLiteral("it asks for the rest only (Range) and gets only the rest"),
              rq.range + QLatin1Char(' ') + QString::number(rq.status) + QLatin1Char(' ') + QString::number(rq.sent));
        check(readAll(modelFileOf(QStringLiteral("t-resume"), QStringLiteral("r.bin"))) == g_data.value(QStringLiteral("t-resume--r.bin"))
                  && ai::isInstalled(*ai::Catalog::builtIn().model(QStringLiteral("t-resume"))),
              QStringLiteral("the finished file is whole and checked (size and SHA-256), the model is installed"));
        check(!QFileInfo::exists(modelFileOf(QStringLiteral("t-resume"), QStringLiteral("r.bin")) + QStringLiteral(".part")), QStringLiteral("no .part file is left"));

        // a server that ignores ranges: the file comes again from its start
        server.mode = Server::IgnoreRanges;
        server.stallPath = QStringLiteral("/t-resume2--r.bin");
        server.stallAt = 200000;
        progressed = 0;
        begin(QStringLiteral("t-resume2"));
        waitFor([&] { return progressed >= 150000; });
        d.cancel();
        waitFor([&] { return finished; });
        const qint64 kept2 = partSize(QStringLiteral("t-resume2"), QStringLiteral("r.bin"));
        server.stallAt = 0;
        begin(QStringLiteral("t-resume2"));
        check(waitFor([&] { return finished; }) && ok, QStringLiteral("a server that refuses ranges (answers 200): the whole file again, and it is whole"), message);
        const Server::Request r2 = server.requests.value(0);
        check(kept2 > 0 && r2.range.startsWith(QLatin1String("bytes=")) && r2.status == 200 && r2.sent == 600000
                  && readAll(modelFileOf(QStringLiteral("t-resume2"), QStringLiteral("r.bin"))) == g_data.value(QStringLiteral("t-resume2--r.bin")),
              QStringLiteral("(the request had a Range, the answer the whole file, the result is right)"), r2.range + QLatin1Char(' ') + QString::number(r2.status));

        // a server that answers a range with 416
        server.mode = Server::Answer416;
        server.stallPath = QStringLiteral("/t-resume3--r.bin");
        server.stallAt = 200000;
        progressed = 0;
        begin(QStringLiteral("t-resume3"));
        waitFor([&] { return progressed >= 150000; });
        d.cancel();
        waitFor([&] { return finished; });
        server.stallAt = 0;
        begin(QStringLiteral("t-resume3"));
        check(waitFor([&] { return finished; }) && ok && server.requests.size() == 2 && server.requests[0].status == 416 && server.requests[1].range.isEmpty()
                  && readAll(modelFileOf(QStringLiteral("t-resume3"), QStringLiteral("r.bin"))) == g_data.value(QStringLiteral("t-resume3--r.bin")),
              QStringLiteral("a server that answers 416: the file is fetched again from its start"), message);

        // a file in parts: the finished part is not fetched again
        server.mode = Server::Ranges;
        server.stallPath = QStringLiteral("/t-parts--big.bin.part2");
        server.stallAt = 100000;
        progressed = 0;
        begin(QStringLiteral("t-parts"));
        waitFor([&] { return progressed >= 300000 + 60000; });
        d.cancel();
        waitFor([&] { return finished; });
        const qint64 keptParts = partSize(QStringLiteral("t-parts"), QStringLiteral("big.bin"));
        server.stallAt = 0;
        begin(QStringLiteral("t-parts"));
        check(waitFor([&] { return finished; }) && ok, QStringLiteral("a file in parts goes on after a stop"), message);
        check(keptParts > 300000 && server.requests.size() == 1 && server.requests[0].path == QLatin1String("/t-parts--big.bin.part2")
                  && server.requests[0].range == QStringLiteral("bytes=%1-").arg(keptParts - 300000)
                  && readAll(modelFileOf(QStringLiteral("t-parts"), QStringLiteral("big.bin"))) == g_data.value(QStringLiteral("t-parts--whole")),
              QStringLiteral("only the part that was stopped is asked for, from where it stopped; the joined file is right"),
              QStringLiteral("%1 requests, %2 %3").arg(server.requests.size()).arg(server.requests.value(0).path, server.requests.value(0).range));
        // MODELS-8: what was kept is checked in a thread of its own; the window is free meanwhile and Cancel works during the check
        ai::removeModel(*ai::Catalog::builtIn().model(QStringLiteral("t-resume")));
        server.mode = Server::Ranges;
        server.stallPath = QStringLiteral("/t-resume--r.bin");
        server.stallAt = 200000;
        progressed = 0;
        begin(QStringLiteral("t-resume"));
        waitFor([&] { return progressed >= 150000; });
        d.cancel();
        waitFor([&] { return finished; });
        const qint64 keptCheck = partSize(QStringLiteral("t-resume"), QStringLiteral("r.bin"));
        server.stallAt = 0;
        int checkingOn = 0, checkingOff = 0;
        auto cconn = QObject::connect(&d, &AiDownloads::checkingChanged, [&](const QString &, bool on) { (on ? checkingOn : checkingOff)++; });
        begin(QStringLiteral("t-resume"));
        check(d.busy() && d.checking() && server.requests.isEmpty(),
              QStringLiteral("MODELS-8: download() returns with the kept part being checked in a thread (no request before it is done)"));
        d.cancel();
        check(waitFor([&] { return finished; }) && !ok && message.contains(QLatin1String("cancel")) && !d.checking() && server.requests.isEmpty(),
              QStringLiteral("MODELS-8: Cancel during the check ends the download at once, nothing was requested"), message);
        check(partSize(QStringLiteral("t-resume"), QStringLiteral("r.bin")) == keptCheck && checkingOn == 1 && checkingOff == 1,
              QStringLiteral("... the kept part stays, the check was announced and ended once"), QStringLiteral("%1 on %2 off").arg(checkingOn).arg(checkingOff));
        begin(QStringLiteral("t-resume"));
        check(waitFor([&] { return finished; }) && ok && server.requests.value(0).range == QStringLiteral("bytes=%1-").arg(keptCheck)
                  && readAll(modelFileOf(QStringLiteral("t-resume"), QStringLiteral("r.bin"))) == g_data.value(QStringLiteral("t-resume--r.bin")),
              QStringLiteral("MODELS-8: after the check the rest is asked for, and the finished file is right"), message);
        QObject::disconnect(cconn);
        QObject::disconnect(conn);
        for (const char *id : {"t-resume", "t-resume2", "t-resume3", "t-parts"})
            ai::removeModel(*ai::Catalog::builtIn().model(QString::fromLatin1(id)));
    }

    // ---------------------------------------------------------------- the pages that use the parts
    std::printf("---- the pages\n");
    {
        OptionsDialog dlg;
        auto *button = dlg.findChild<QPushButton *>(QStringLiteral("optAiAllModels"));
        check(button != nullptr, QStringLiteral("File > Options > General > AI Models has the \"All Models...\" button"));
        auto *summary = dlg.findChild<QLabel *>(QStringLiteral("optAiModelsSummary"));
        check(summary && summary->text().contains(QLatin1String(" of ")), QStringLiteral("and tells how many models are downloaded"), summary ? summary->text() : QString());
        dlg.setModal(true);   // as File > Options is opened
        dlg.show();
        if (button)
            button->click();
        AiModelWindow *w = nullptr;
        for (QWidget *t : QApplication::topLevelWidgets())
            if (t->objectName() == QLatin1String("aiModelWindow") && t->isVisible())
                w = qobject_cast<AiModelWindow *>(t);
        check(w && w->kinds().isEmpty() && w->windowModality() == Qt::WindowModal,
              QStringLiteral("it opens the window with all functions; the Options window (modal) is blocked by it, not the other way round"));
        if (w) {
            shot(w, QStringLiteral("window-from-options"));
            w->close();
        }
    }
    {
        // the install dialog of Handwriting: the engine line and the menus
        handwriting::OnnxRecognizer *r = handwriting::installOnnxRecognizer(nullptr);
        bool seen = false, rowsOk = false;
        QTimer::singleShot(300, [&] {
            if (QWidget *m = QApplication::activeModalWidget()) {
                if (auto *form = m->findChild<AiModelForm *>(QStringLiteral("hwModelForm"))) {
                    seen = true;
                    rowsOk = form->entries(AiModelForm::Row::Engine).size() == 2 && m->findChild<QWidget *>(QStringLiteral("hwEngineBar")) != nullptr;
                    shot(m, QStringLiteral("handwriting-install"));
                }
                m->close();
            }
        });
        handwriting::Recognizer::installer().install(nullptr);
        check(seen && rowsOk, QStringLiteral("the Handwriting install dialog has the engine line and the model menus (line model, word list)"));
        handwriting::Recognizer::setCurrent(nullptr);
        delete r;
    }

    {
        // Android 0.100.0 (the tablet's system test, S-J10): the window opened from a dialog closes when the dialog ends,
        // while the dialog is whole (as its child it was hidden in the dialog's destruction, and Android gave the focus back
        // to the dialog half gone: a crash)
        auto *owner = new QDialog;
        owner->resize(400, 300);
        owner->show();
        QTest::qWait(200);
        QPointer<AiModelWindow> mw = AiModelWindow::open({QStringLiteral("tts")}, owner);
        QTest::qWait(200);
        const bool shown = mw && mw->isVisible() && mw->parentWidget() == owner;
        struct CloseSpy : QObject {
            bool closed = false;
            bool eventFilter(QObject *, QEvent *e) override
            {
                closed = closed || e->type() == QEvent::Close;
                return false;
            }
        } spy;
        if (mw)
            mw->installEventFilter(&spy);
        owner->reject();
        // (closed, not only hidden with the dialog: without the fix it was destroyed later as the dialog's child)
        const bool closedAtEnd = spy.closed && (!mw || !mw->isVisible());
        if (mw)
            mw->removeEventFilter(&spy);
        delete owner;
        QTest::qWaitFor([&] { return shown && closedAtEnd && !mw; }, 5000); // (405: waits for the state, at most 5 s)
        check(shown && closedAtEnd && !mw, QStringLiteral("a model window opened from a dialog closes when the dialog ends, before the dialog goes"),
              QStringLiteral("shown %1, closed at the end %2").arg(shown).arg(closedAtEnd));
    }

    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
