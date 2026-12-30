// 0.111.0 (issue #104), 0.114.0: the list of all AI models (File > Options > General > AI Models; a window until 0.113) and the line "x of y models are
// downloaded" with the models that an add-on brings itself (tool interface 1.8, ui/ToolAiModels.*), on the Translation Helper's own
// sources (xvfb-run -a ./qb_v0111i_tests /tmp/shots; exit code = number of failed checks). Each part is a process of its own, because
// a loaded tool stays loaded and both catalogs are read once:
//   real, german   the helper's own list beside the program's own: the four models and not the dictionary, what each needs and whether it
//                  fits, the state, Remove, the options page of the helper following; the window in both languages
//   work           a small list from a server on this computer: Download, its progress, Cancel, going on, the license question, a
//                  download begun on the helper's page, the dictionary's download, a file that is not right
//   old            a helper that was built before the interface: the window works and says that the add-on has to be updated
//                  (QB_V0111I_OLD_HELPER=<libqb-translation-proofreading.so of version 2.1>: with that plug-in instead of a stand-in)
//   off            without a helper, and with one that is switched off
#include "ModelStore.h"
#include "OptionsPage.h"
#include "TranslateTool.h"

#include "compile/PluginManager.h"
#include "core/AiCatalog.h"
#include "core/Addons.h"
#include "core/SystemMemory.h"
#include "qbtest_child.h"
#include "ui/AiDownloads.h"
#include "ui/AiModelList.h"
#include "ui/AppSettings.h"
#include "ui/OptionsDialog.h"
#include "ui/Theme.h"
#include "ui/ToolAiModels.h"
#include "ui/ToolHost.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPluginLoader>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QStyleFactory>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTranslator>
#include <QTreeWidget>

#include <cstdio>
#include <functional>

using namespace qb;

static int failures = 0;
static QString outDir;
static const qint64 GB = 1024LL * 1024 * 1024;
static const QString kTool = QStringLiteral("translation-proofreading");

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
static bool waitFor(const std::function<bool()> &cond, int ms = 15000)
{
    QElapsedTimer t;
    t.start();
    while (!cond() && t.elapsed() < ms)
        QTest::qWait(10);
    return cond();
}
static void shot(QWidget *w, const QString &name)
{
    QTest::qWait(200);
    w->grab().save(outDir + QLatin1Char('/') + name + QLatin1String(".png"));
}
static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(data);
}
static QString key(const char *id) { return kTool + QLatin1Char(':') + QLatin1String(id); }
static QPushButton *button(QWidget *w, const char *name) { return w->findChild<QPushButton *>(QLatin1String(name)); }
static QString detail(QWidget *w) { return w->findChild<QLabel *>(QStringLiteral("aiWindowDetail"))->text(); }
// what the program and the helper see of the memory: both read the same machine
static void machine(double totalGb, double freeGb)
{
    sysmem::setFakeRam(sysmem::Figures{qint64(totalGb * double(GB)), qint64(freeGb * double(GB))});
    qputenv("TP_TEST_MEMINFO_MB", QByteArray::number(qint64(totalGb * 1024)) + ',' + QByteArray::number(qint64(freeGb * 1024)));
}

// a server on this computer: whole files, the rest of a file (Range), and one that stops sending after a while
class Server : public QTcpServer
{
public:
    QHash<QString, QByteArray> files;
    QString stall;            // this file: only a good half of it comes, then nothing (without a Range)
    QStringList asked;
    explicit Server(QObject *parent = nullptr) : QTcpServer(parent)
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = nextPendingConnection()) {
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
                connect(s, &QTcpSocket::readyRead, this, [this, s] {
                    const QByteArray req = s->property("req").toByteArray() + s->readAll();
                    s->setProperty("req", req);
                    if (req.contains("\r\n\r\n"))
                        answer(s, req);
                });
            }
        });
    }

private:
    void answer(QTcpSocket *s, const QByteArray &req)
    {
        const QString name = QString::fromLatin1(req.split(' ').value(1)).mid(1);
        qint64 from = 0;
        for (const QByteArray &l : req.split('\n'))
            if (l.toLower().startsWith("range: bytes="))
                from = l.mid(13).split('-').value(0).toLongLong();
        asked << name + (from > 0 ? QStringLiteral("+") : QString());
        const QByteArray data = files.value(name), body = data.mid(from);
        if (data.isEmpty()) {
            s->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        } else {
            s->write((from > 0 ? QByteArray("HTTP/1.1 206 Partial Content\r\nContent-Range: bytes ") + QByteArray::number(from) + '-'
                                     + QByteArray::number(data.size() - 1) + '/' + QByteArray::number(data.size()) + "\r\n"
                               : QByteArray("HTTP/1.1 200 OK\r\n"))
                     + "Content-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n");
            if (name == stall && from == 0) {
                s->write(body.left(body.size() / 2));
                s->flush();
                // (Qt tells the progress before it hands over the bytes: a little more, and then nothing)
                QTimer::singleShot(300, s, [s, body] {
                    s->write(body.mid(body.size() / 2, body.size() / 10));
                    s->flush();
                });
                return;
            }
            s->write(body);
        }
        s->flush();
        s->disconnectFromHost();
    }
};

// a helper as it was before the program could ask it for its models (add-on 2.1, tool interface 1.7)
class OldHelper : public QObject, public tools::ToolInterface, public tools::ToolLicenses
{
    Q_OBJECT
    Q_INTERFACES(qb::tools::ToolInterface qb::tools::ToolLicenses)
public:
    QString id() const override { return kTool; }
    QString name() const override { return QStringLiteral("Translation Helper"); }
    QString version() const override { return QStringLiteral("2.1"); }
    QList<tools::Command> commands() const override { return {}; }
    void setHost(tools::ToolHost *) override {}
    void run(const QString &) override {}
    QString optionsPage() const override { return QString(); }
    tools::OptionsSection *createOptions(QWidget *) override { return nullptr; }
    void shutdown() override {}
    int openWindows() const override { return 0; }
    QString licenseText() const override { return QStringLiteral("- A model"); }
};

static tp::TranslateTool *addHelper()
{
    auto *t = new tp::TranslateTool;
    compile::PluginManager::instance().addToolForTests(t);
    toolhost::host().attachTools();
    return t;
}

// a model of the helper's list as a finished download leaves it (files of the right size; they take no room on the disk)
static void install(tp::TranslateTool *t, const QString &id)
{
    const QString dir = t->store()->modelsDir() + QLatin1Char('/') + id;
    QDir().mkpath(dir);
    for (const tp::CatalogFile &f : t->store()->model(id)->files) {
        QFile file(dir + QLatin1Char('/') + f.name);
        if (file.open(QIODevice::WriteOnly))
            file.resize(f.size);
    }
    writeFile(dir + QStringLiteral("/checked.txt"), "checked");
}

// what the program lists by itself
static QStringList ownIds()
{
    QStringList ids;
    for (const ai::CatalogModel &m : ai::Catalog::builtIn().models)
        ids << m.id;   // (0.114.0: with the voices and the styles of Read Aloud)
    return ids;
}

static int partReal(bool german)
{
    machine(15.6, 13);
    tp::TranslateTool *tool = addHelper();
    const QStringList own = ownIds(), helpers{key("hy-mt3-7b"), key("hy-mt3-7b-small"), key("qwen3-4b"), key("qwen3-1.7b"), key("wiktionary-de")};
    install(tool, QStringLiteral("qwen3-1.7b"));
    install(tool, QStringLiteral("wiktionary-de"));

    if (german) {
        AiModelList win({});
        win.resize(900, 640);
        win.show();
        win.selectModel(key("hy-mt3-7b-small"));
        check(win.rowText(key("hy-mt3-7b"), 1) == QString::fromUtf8("Übersetzungshelfer") && win.rowText(key("hy-mt3-7b"), 5) == QLatin1String("Nicht heruntergeladen")
                  && win.rowText(key("qwen3-1.7b"), 5) == QLatin1String("Heruntergeladen"),
              QStringLiteral("the German window: function and state"), win.rowText(key("hy-mt3-7b"), 1) + QLatin1Char('/') + win.rowText(key("qwen3-1.7b"), 5));
        const QString summary = tool->store()->model(QStringLiteral("hy-mt3-7b-small"))->summary;
        check(!detail(&win).contains(summary.left(30)) && detail(&win).contains(QLatin1String("Modell")), QStringLiteral("... and the model is described in German"), detail(&win));
        shot(&win, QStringLiteral("all-models-de"));
        return failures;
    }

    AiModelList win({});
    win.setConfirmRemove(false);
    win.resize(900, 640);
    win.show();
    check(!own.isEmpty() && win.modelIds() == own + helpers,
          QStringLiteral("the list: after the program's own models the four of the Translation Helper (issue #104) and its dictionary (0.114.0)"), win.modelIds().join(QLatin1Char(' ')));
    check(win.rowText(key("hy-mt3-7b"), 0) == QLatin1String("Hy-MT3 7B (Tencent)") && win.rowText(key("hy-mt3-7b"), 1) == QLatin1String("Translation Helper"),
          QStringLiteral("a row has the model's name and its function"), win.rowText(key("hy-mt3-7b"), 1));
    check(win.rowText(key("hy-mt3-7b"), 2) == QLatin1String("4.8 GB") && win.rowText(key("hy-mt3-7b"), 3) == QLatin1String("5.4 GB")
              && win.rowText(key("qwen3-1.7b"), 2) == QLatin1String("1.6 GB"),
          QStringLiteral("... its size on the disk and in the memory"), win.rowText(key("hy-mt3-7b"), 2) + QLatin1Char('/') + win.rowText(key("hy-mt3-7b"), 3) + QLatin1Char('/') + win.rowText(key("qwen3-1.7b"), 2));
    check(win.rowText(key("hy-mt3-7b"), 4) == QLatin1String("Fits") && win.rowText(key("hy-mt3-7b"), 5) == QLatin1String("Not downloaded") && win.rowText(key("qwen3-1.7b"), 5) == QLatin1String("Downloaded"),
          QStringLiteral("... whether it fits this computer, and its state"), win.rowText(key("hy-mt3-7b"), 4) + QLatin1Char('/') + win.rowText(key("qwen3-1.7b"), 5));
    win.selectModel(key("hy-mt3-7b"));
    check(detail(&win).contains(QLatin1String("the best translations")) && detail(&win).contains(QLatin1String("Tencent")) && detail(&win).contains(QLatin1String("licenses/LICENSE-2.0")),
          QStringLiteral("below the table: what it does, its maker, its license"), detail(&win));
    check(button(&win, "aiWindowDownload")->isEnabled() && !button(&win, "aiWindowRemove")->isEnabled(), QStringLiteral("a model that is not there: Download is on, Remove is off"));
    shot(&win, QStringLiteral("all-models"));
    check(AiModelList({QStringLiteral("tts")}).modelIds() == [] {
              QStringList ids;
              for (const ai::CatalogModel &m : ai::Catalog::builtIn().ofKinds({QStringLiteral("tts")}))
                  ids << m.id;
              return ids;
          }(), QStringLiteral("the window of one function lists that function's models only"));
    check(win.outdatedText().isEmpty(), QStringLiteral("no add-on is called too old"), win.outdatedText());
    check(win.rowText(key("wiktionary-de"), 1) == QLatin1String("Dictionary") && win.rowText(key("wiktionary-de"), 5) == QLatin1String("Downloaded")
              && win.rowText(key("wiktionary-de"), 3) == QLatin1String("-"),
          QStringLiteral("the dictionary's row: its function, its state, and no memory"), win.rowText(key("wiktionary-de"), 1) + QLatin1Char('/') + win.rowText(key("wiktionary-de"), 3));

    // the list in File > Options, and the helper's own page
    OptionsDialog dlg;
    auto *list = dlg.findChild<AiModelList *>(QStringLiteral("aiModelList"));
    check(list && list->modelIds() == own + helpers, QStringLiteral("File > Options > General > AI Models lists the same"));
    if (!list)
        return failures;
    install(tool, QStringLiteral("qwen3-4b"));
    emit tool->store()->changed();
    auto *state = dlg.findChild<QLabel *>(QStringLiteral("tpState:qwen3-4b"));
    check(state && state->text().startsWith(QLatin1String("Downloaded and checked.")) && list->rowText(key("qwen3-4b"), 5) == QLatin1String("Downloaded")
              && win.rowText(key("qwen3-4b"), 5) == QLatin1String("Downloaded"),
          QStringLiteral("a model that comes on the helper's page is in every list at once"), list->rowText(key("qwen3-4b"), 5));
    win.selectModel(key("qwen3-4b"));
    QSignalSpy told(&win, &AiModelList::changed);
    button(&win, "aiWindowRemove")->click();
    check(!QFileInfo::exists(tool->store()->modelsDir() + QStringLiteral("/qwen3-4b")) && win.rowText(key("qwen3-4b"), 5) == QLatin1String("Not downloaded")
              && win.message() == QLatin1String("Qwen3 4B (Qwen team, Alibaba Cloud) is removed.") && told.count() == 1,
          QStringLiteral("Remove deletes the helper's files of that model"), win.message());
    // (with too little room or memory for the model the page says that instead)
    const QString problem = tool->store()->downloadProblem(QStringLiteral("qwen3-4b"));
    check(state && (problem.isEmpty() ? state->text().startsWith(QLatin1String("Not downloaded")) : state->text() == problem)
              && list->rowText(key("qwen3-4b"), 5) == QLatin1String("Not downloaded"),
          QStringLiteral("... and the helper's page and the list in the options say so"), state ? state->text() : QString());
    check(tool->store()->isInstalled(QStringLiteral("qwen3-1.7b")) && tool->store()->isInstalled(QStringLiteral("wiktionary-de")), QStringLiteral("... the other files stay"));

    // a question before the removal; No keeps the model
    win.setConfirmRemove(true);
    win.selectModel(key("qwen3-1.7b"));
    QString asked;
    QTimer::singleShot(200, [&asked] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            asked = box->text();
            box->button(QMessageBox::No)->click();
        }
    });
    button(&win, "aiWindowRemove")->click();
    check(asked.contains(QLatin1String("Qwen3 1.7B")) && tool->store()->isInstalled(QStringLiteral("qwen3-1.7b")), QStringLiteral("Remove asks first; No keeps the model"), asked);

    // smaller computers: the program's rule (80 % of the memory) and the helper's own (75 %)
    machine(7.0, 5);
    win.refresh();
    win.selectModel(key("hy-mt3-7b"));
    check(win.rowText(key("hy-mt3-7b"), 4) == QLatin1String("Does not fit") && !button(&win, "aiWindowDownload")->isEnabled() && detail(&win).contains(QLatin1String("7.0 GB, too little for it"))
              && detail(&win).count(QLatin1String("7.0 GB")) == 1,
          QStringLiteral("a model that the helper would refuse on this computer does not fit, with the reason, and cannot be downloaded"), detail(&win));
    check(win.rowText(key("hy-mt3-7b-small"), 4) == QLatin1String("Fits") && win.rowText(key("qwen3-4b"), 4) == QLatin1String("Does not fit"),
          QStringLiteral("... and a smaller one does fit"), win.rowText(key("hy-mt3-7b-small"), 4) + QLatin1Char('/') + win.rowText(key("qwen3-4b"), 4));
    machine(7.6, 4);
    win.refresh();
    win.selectModel(key("hy-mt3-7b"));
    check(win.rowText(key("hy-mt3-7b"), 4) == QLatin1String("Fits later") && button(&win, "aiWindowDownload")->isEnabled(), QStringLiteral("other programs must give room first: Fits later"),
          win.rowText(key("hy-mt3-7b"), 4));

    // one place says which models there are, in which order
    QStringList inOrder;
    for (const tp::CatalogModel &m : tool->store()->models())
        if (m.type != QLatin1String("data") && !tp::TranslateTool::modelOrder().contains(m.id))
            inOrder << m.id;
    check(inOrder.isEmpty(), QStringLiteral("every model of the helper's catalog has its place in the order"), inOrder.join(QLatin1Char(' ')));

    // the add-on is switched off in the Add-on Manager (it goes with the next start)
    writeFile(addons::addonsRoot() + QLatin1Char('/') + kTool + QStringLiteral("/manifest.json"),
              R"({"format": 1, "kind": "addon", "id": "translation-proofreading", "name": "Translation Helper", "version": "2.2", "minApp": "0.93.0", "files": []})");
    addons::setEnabled(kTool, false);
    win.refresh();
    check(win.modelIds() == own && win.outdatedText().isEmpty(), QStringLiteral("the helper switched off: its models are not listed"),
          win.modelIds().join(QLatin1Char(' ')) + win.outdatedText());
    addons::setEnabled(kTool, true);
    win.refresh();
    check(win.modelIds() == own + helpers, QStringLiteral("... and back when it is switched on again"));
    return failures;
}

static int partWork()
{
    machine(15.6, 13);
    Server server;
    check(server.listen(QHostAddress::LocalHost), QStringLiteral("(a server on this computer)"));
    qputenv("QB_TP_MODEL_SOURCE", QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort()).toUtf8());
    QTemporaryDir work;
    auto file = [&server](const QString &asset, int size, char fill) {
        const QByteArray data(size, fill);
        server.files.insert(asset, data);
        return QJsonObject{{"name", asset.section(QLatin1Char('-'), -1)}, {"asset", asset}, {"size", size},
                           {"sha256", QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex())}};
    };
    auto model = [](const char *id, const char *type, const QJsonObject &f, const QJsonObject &more = {}) {
        QJsonObject o{{"id", id}, {"title", QString::fromLatin1(id).toUpper()}, {"kinds", QJsonArray{QLatin1String(type) == QLatin1String("data") ? "dictionary" : "translator"}},
                      {"type", type}, {"summary", "A model of the checks."}, {"license", "Test-1.0"}, {"licenseUrl", "https://example.org/license"}, {"credit", "by the checks"},
                      {"memoryMB", 100}, {"sizeMB", 1}, {"files", QJsonArray{f}}};
        for (auto it = more.begin(); it != more.end(); ++it)
            o.insert(it.key(), it.value());
        return o;
    };
    const QJsonArray list{model("qwen3-1.7b", "chat", file(QStringLiteral("a-model.bin"), 600000, 'a')),
                          model("hy-mt3-7b", "gguf", file(QStringLiteral("b-model.gguf"), 400000, 'b'), {{"nonCommercial", true}}),
                          model("extra", "chat", file(QStringLiteral("c-model.bin"), 300000, 'c')),
                          model("wiktionary-de", "data", file(QStringLiteral("d-de.qz"), 200000, 'd'))};
    writeFile(work.filePath(QStringLiteral("catalog.json")), QJsonDocument(QJsonObject{{"release", "none"}, {"models", list}}).toJson());
    qputenv("TP_TEST_CATALOG", work.filePath(QStringLiteral("catalog.json")).toUtf8());
    server.files.insert(QStringLiteral("c-model.bin"), QByteArray(300000, 'x'));   // (not the file the catalog names)
    tp::TranslateTool *tool = addHelper();

    AiModelList win({});
    win.setConfirmRemove(false);
    win.show();
    auto *progress = win.findChild<QProgressBar *>(QStringLiteral("aiWindowProgress"));
    auto *download = button(&win, "aiWindowDownload"), *remove = button(&win, "aiWindowRemove"), *cancel = button(&win, "aiWindowCancel");
    check(win.modelIds().mid(ownIds().size()) == QStringList{key("hy-mt3-7b"), key("qwen3-1.7b"), key("extra"), key("wiktionary-de")}, QStringLiteral("a model without a place in the order comes last, before the dictionary"),
          win.modelIds().join(QLatin1Char(' ')));
    // the options, open at the same time
    OptionsDialog dlg;
    auto *state = dlg.findChild<QLabel *>(QStringLiteral("tpState:qwen3-1.7b"));
    auto *stop = dlg.findChild<QPushButton *>(QStringLiteral("tpDownload"));
    auto *line = dlg.findChild<QLabel *>(QStringLiteral("tpDownloadText"));
    if (!line || !state || !stop || !progress) {
        check(false, QStringLiteral("(the parts of the options)"));
        return failures;
    }

    // Download, Cancel, and on from there
    server.stall = QStringLiteral("a-model.bin");
    win.selectModel(key("qwen3-1.7b"));
    download->click();
    check(waitFor([&] { return progress->value() > 400; }) && win.isBusy() && cancel->isVisible() && !download->isEnabled()
              && win.message() == QLatin1String("Downloading QWEN3-1.7B..."),
          QStringLiteral("Download fetches the model with the helper's own store, with its progress"), win.message() + QLatin1Char(' ') + QString::number(progress->value()));
    check(stop->text() == QLatin1String("Stop") && state->text().startsWith(QLatin1String("Downloading")) && line->text().startsWith(QLatin1String("QWEN3-1.7B")),
          QStringLiteral("the helper's page shows the same download"), stop->text() + QLatin1Char('/') + state->text() + QLatin1Char('/') + line->text());
    {
        AiModelList second({});
        check(second.isBusy() && second.message().startsWith(QLatin1String("Downloading QWEN3")) && !button(&second, "aiWindowDownload")->isEnabled(),
              QStringLiteral("a list opened meanwhile shows it too"), second.message());
    }
    // the program's own downloads go another way: their news does not touch the one that is shown
    emit AiDownloads::instance().progress(QStringLiteral("another"), 1, 100);
    emit AiDownloads::instance().finished(QStringLiteral("another"), false, QStringLiteral("Another one ended."));
    check(win.isBusy() && progress->value() > 400 && cancel->isVisible() && win.message() == QLatin1String("Another one ended."),
          QStringLiteral("a download of the program that ends meanwhile is told, and this one goes on"), win.message());
    cancel->click();
    check(waitFor([&] { return !win.isBusy(); }) && win.message().startsWith(QLatin1String("Download stopped.")) && !cancel->isVisible(), QStringLiteral("Cancel stops it"), win.message());
    check(remove->isEnabled() && remove->text() == QLatin1String("Remove Partial Download") && win.rowText(key("qwen3-1.7b"), 5) == QLatin1String("Not downloaded"),
          QStringLiteral("... what was fetched is kept and can be removed"), remove->text());
    server.asked.clear();
    download->click();
    check(waitFor([&] { return !win.isBusy(); }) && server.asked == QStringList{QStringLiteral("a-model.bin+")} && tool->store()->isInstalled(QStringLiteral("qwen3-1.7b"))
              && win.rowText(key("qwen3-1.7b"), 5) == QLatin1String("Downloaded") && win.message() == QLatin1String("QWEN3-1.7B is ready."),
          QStringLiteral("Download again goes on where it stopped, and the model is there"), server.asked.join(QLatin1Char(' ')) + QLatin1Char('/') + win.message());
    check(state->text().startsWith(QLatin1String("Downloaded and checked.")), QStringLiteral("the helper's page knows it"), state->text());

    // the license question is the helper's
    win.selectModel(key("hy-mt3-7b"));
    server.asked.clear();
    QString question;
    auto answer = [&question](bool yes) {
        QTimer::singleShot(200, [&question, yes] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box)
                return;
            question = box->objectName() + QLatin1Char(' ') + box->text();
            for (QAbstractButton *b : box->buttons())
                if (box->buttonRole(b) == (yes ? QMessageBox::AcceptRole : QMessageBox::RejectRole)) {
                    b->click();
                    return;
                }
        });
    };
    answer(false);
    download->click();
    check(question.startsWith(QLatin1String("tpLicenseAsk")) && question.contains(QLatin1String("Test-1.0")) && !win.isBusy() && server.asked.isEmpty()
              && !tool->setting(QStringLiteral("accepted/hy-mt3-7b")).toBool(),
          QStringLiteral("a model whose license needs a yes: the helper's question comes first, and Cancel downloads nothing"), question);
    answer(true);
    download->click();
    check(waitFor([&] { return !win.isBusy() && tool->store()->isInstalled(QStringLiteral("hy-mt3-7b")); }) && tool->setting(QStringLiteral("accepted/hy-mt3-7b")).toBool(),
          QStringLiteral("... Accept and Download fetches it"), win.message());

    // a file that is not the right one
    win.selectModel(key("extra"));
    QSignalSpy told(&win, &AiModelList::changed);
    download->click();
    check(waitFor([&] { return !win.isBusy(); }) && win.message().contains(QLatin1String("was not right and was deleted")) && win.rowText(key("extra"), 5) == QLatin1String("Not downloaded") && told.isEmpty(),
          QStringLiteral("a wrong file is refused, and the window says why"), win.message());

    // 0.114.0: the dictionary is in the list, too: its download, whoever began it, is shown as any other
    server.stall = QStringLiteral("d-de.qz");
    tool->store()->download(QStringLiteral("wiktionary-de"));
    check(waitFor([&] { return win.isBusy() && server.asked.contains(QLatin1String("d-de.qz")) && progress->value() > 0; }) && cancel->isVisible(),
          QStringLiteral("a download of the dictionary that began on the helper's page is shown in the list"), win.message());
    check(!tool->downloadAiModel(QStringLiteral("extra"), &win, nullptr), QStringLiteral("... and a model has to wait for it"));
    cancel->click();
    check(waitFor([&] { return !win.isBusy() && !tool->store()->busy(); }), QStringLiteral("... Cancel stops it"), win.message());
    server.stall.clear();
    win.selectModel(key("wiktionary-de"));
    download->click();
    check(waitFor([&] { return !win.isBusy() && tool->store()->isInstalled(QStringLiteral("wiktionary-de")); }) && win.rowText(key("wiktionary-de"), 5) == QLatin1String("Downloaded"),
          QStringLiteral("the list downloads the dictionary"), win.message());
    remove->click();
    check(!tool->store()->isInstalled(QStringLiteral("wiktionary-de")) && win.rowText(key("wiktionary-de"), 5) == QLatin1String("Not downloaded"),
          QStringLiteral("... and removes it"), win.message());

    // from a folder (a computer without a connection): the right files are taken, wrong ones are refused
    QTemporaryDir usb;
    writeFile(usb.filePath(QStringLiteral("d-de.qz")), server.files.value(QStringLiteral("d-de.qz")));
    server.asked.clear();
    win.importSelected(usb.path());
    check(waitFor([&] { return !win.isBusy(); }) && tool->store()->isInstalled(QStringLiteral("wiktionary-de")) && server.asked.isEmpty(),
          QStringLiteral("From Folder takes the dictionary's files, checked, without a download"), win.message());
    win.selectModel(key("extra"));
    writeFile(usb.filePath(QStringLiteral("c-model.bin")), QByteArray(300000, 'x'));
    win.importSelected(usb.path());
    check(waitFor([&] { return !win.isBusy(); }) && !tool->store()->isInstalled(QStringLiteral("extra")) && win.rowText(key("extra"), 5) == QLatin1String("Not downloaded") && !win.message().isEmpty(),
          QStringLiteral("... and refuses a file that is not the right one, saying so"), win.message());

    // the interface refuses what is not in the catalog
    QString why;
    check(!tool->removeAiModel(QStringLiteral("../.."), &why) && !why.isEmpty() && !tool->downloadAiModel(QStringLiteral("../.."), &win, &why) && !why.isEmpty()
              && !tool->importAiModel(QStringLiteral("../.."), usb.path(), &why) && !why.isEmpty(),
          QStringLiteral("an unknown name is neither removed nor fetched through the interface"), why);
    return failures;
}

static int partOld(bool german)
{
    tools::ToolInterface *old = new OldHelper;
    if (const QString real = qEnvironmentVariable("QB_V0111I_OLD_HELPER"); !real.isEmpty()) {
        QPluginLoader loader(real);
        old = qobject_cast<tools::ToolInterface *>(loader.instance());
        check(old && old->version() == QLatin1String("2.1"), QStringLiteral("(the helper's own plug-in of version 2.1)"), loader.errorString());
        if (!old)
            return failures;
    }
    compile::PluginManager::instance().addToolForTests(old);
    toolhost::host().attachTools();
    AiModelList win({});
    win.resize(900, 640);
    win.show();
    check(win.modelIds() == ownIds() && !win.modelIds().isEmpty(), QStringLiteral("a helper of version 2.1: the window lists the program's models"), win.modelIds().join(QLatin1Char(' ')));
    const QString text = win.outdatedText();
    check(german ? text.contains(QLatin1String("Die Version 2.1 ist zu alt")) && text.contains(QLatin1String("Hilfe > Erweiterungen und Updates")) && !text.contains(QLatin1Char('%'))
                 : text.contains(QLatin1String("its version 2.1 is too old")) && text.contains(QLatin1String("Help > Add-ons and Updates"))
                       && text.contains(QLatin1String("Repair Parts")),
          QStringLiteral("... and says that the add-on has to be updated"), text);
    shot(&win, german ? QStringLiteral("old-helper-de") : QStringLiteral("old-helper"));
    if (german)
        return failures;
    check(AiModelList({QStringLiteral("tts")}).outdatedText().isEmpty(), QStringLiteral("... not in the window of one function"));
    ToolAiModels &t = ToolAiModels::instance();
    QString why;
    check(!t.busy() && !t.download(key("hy-mt3-7b"), &win, &why) && !t.remove(key("hy-mt3-7b"), &why), QStringLiteral("... and nothing is asked of it that it does not have"));
    return failures;
}

static int partOff()
{
    AiModelList win({});
    win.show();
    check(win.modelIds() == ownIds() && !win.modelIds().isEmpty() && win.outdatedText().isEmpty(), QStringLiteral("without the Translation Helper: the program's models, and no word about it"),
          win.modelIds().join(QLatin1Char(' ')) + win.outdatedText());
    return failures;
}

int main(int argc, char **argv)
{
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("QB_NO_DIALOGS", "1");
    for (const char *proxy : {"http_proxy", "https_proxy", "HTTP_PROXY", "HTTPS_PROXY", "all_proxy", "ALL_PROXY"})
        qunsetenv(proxy);
    const QString part = argc > 2 ? QString::fromLatin1(argv[2]) : QString();
    const bool german = part.endsWith(QLatin1String("german"));
    if (!part.isEmpty())
        qputenv("QB_LANGUAGE", german ? "de" : "en");
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0111iTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0111iTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    if (part.isEmpty()) {
        for (const char *p : {"real", "german", "work", "old", "old-german", "off"}) {
            std::printf("---- %s\n", p);
            std::fflush(stdout);
            QProcess child;
            child.setProcessChannelMode(QProcess::MergedChannels);
            // (Android: a second process of the app, tests/qbtest_child.h; its output is printed when it has ended)
            child.start(qbtest::selfProgram(), qbtest::selfArgs({outDir, QLatin1String(p)}));
            const bool ended = child.waitForFinished(240000) && child.exitStatus() == QProcess::NormalExit;
            std::printf("%s", child.readAll().constData());
            std::fflush(stdout);
            if (!ended)
                check(false, QStringLiteral("the part %1 ran to its end").arg(QLatin1String(p)), child.errorString());
            else
                failures += child.exitCode();
        }
        std::printf("\n%d failure(s)\n", failures);
        return failures;
    }
    QLocale::setDefault(QLocale::c());
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.save();
    theme::apply();
    QTranslator de;
    if (german) {
        check(de.load(QStringLiteral(":/translations/quillbinder_de.qm")), QStringLiteral("(the German texts)"));
        QCoreApplication::installTranslator(&de);
    }
    const int result = part == QLatin1String("real") || part == QLatin1String("german") ? partReal(german)
                       : part == QLatin1String("work")                                  ? partWork()
                       : part.startsWith(QLatin1String("old"))                          ? partOld(german)
                                                                                        : partOff();
    std::fflush(stdout);
    home.remove();
    return qMin(result, 100); // (Android: the launcher hands the exit code to the suite's own process and ends without unloading the tools)
}

#include "v0111i_tests.moc"
