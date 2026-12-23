// The Translation Helper's DeepL choice (2.1): off until the writer switches it on, nothing sent before the writer presses the button,
// what a request holds, the key's place, the warnings, and what the writer reads when something goes wrong. A small web server of the
// checks takes DeepL's place (TP_TEST_DEEPL_URL, test builds only); the real DeepL is not asked.
// Screenshots go into TP_SHOTS (default: build/screenshots).
#include "DeepL.h"
#include "FakeHost.h"
#include "LockingEngine.h"
#include "OptionsPage.h"
#include "Panel.h"
#include "TranslateTool.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFrame>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QtTest>

using namespace tp;

namespace {

const QString kFree = QStringLiteral("11111111-2222-3333-4444-555555555555:fx");
const QString kPaid = QStringLiteral("aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee"), kOther = QStringLiteral("66666666-7777-8888-9999-000000000000");

// The stand-in: HTTP/1.1, one answer for each request; translates "Das Haus ist alt." and wraps everything else.
class Server : public QTcpServer
{
public:
    struct Request {
        QByteArray method, path, authorization, agent;
        QJsonObject body;
        int bytes = 0;
    };
    struct Answer {
        int status = 200;
        QByteArray headers;
        QByteArray body;   // empty: the translation
    };
    QList<Request> requests;
    QList<Answer> answers;   // for the next requests, one each; none left: a good answer
    bool silent = false;     // takes the request and says nothing

    Server()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = nextPendingConnection()) {
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
                connect(s, &QTcpSocket::readyRead, this, [this, s] { read(s); });
            }
        });
    }
    QString url() const { return QStringLiteral("http://127.0.0.1:%1").arg(serverPort()); }

private:
    QHash<QTcpSocket *, QByteArray> m_in;
    void read(QTcpSocket *s)
    {
        QByteArray &in = m_in[s];
        in += s->readAll();
        const qsizetype head = in.indexOf("\r\n\r\n");
        if (head < 0)
            return;
        Request r;
        qsizetype length = 0;
        const QList<QByteArray> lines = in.left(head).split('\n');
        r.method = lines.value(0).split(' ').value(0);
        r.path = lines.value(0).split(' ').value(1);
        for (const QByteArray &l : lines.mid(1)) {
            const qsizetype colon = l.indexOf(':');
            const QByteArray name = l.left(colon).toLower(), value = l.mid(colon + 1).trimmed();
            if (name == "content-length")
                length = value.toLongLong();
            else if (name == "authorization")
                r.authorization = value;
            else if (name == "user-agent")
                r.agent = value;
        }
        if (in.size() < head + 4 + length)
            return;
        r.bytes = int(length);
        r.body = QJsonDocument::fromJson(in.mid(head + 4, length)).object();
        in.remove(0, head + 4 + length);
        requests << r;
        if (silent)
            return;
        Answer a = answers.isEmpty() ? Answer() : answers.takeFirst();
        if (a.status == 200 && a.body.isEmpty()) {
            if (r.path == "/v2/usage") {
                a.body = r.authorization.contains(kPaid.toLatin1()) ? QByteArrayLiteral("{\"character_count\":12345,\"character_limit\":1000000}")
                                                         : QByteArrayLiteral("{\"character_count\":777,\"character_limit\":1000000000000}");
            } else {
                QJsonArray t;
                for (const QJsonValue &v : r.body.value(QStringLiteral("text")).toArray())
                    t << QJsonObject{{"detected_source_language", "DE"}, {"text", translated(v.toString())}};
                a.body = QJsonDocument(QJsonObject{{"translations", t}}).toJson();
            }
        }
        s->write("HTTP/1.1 " + QByteArray::number(a.status) + " x\r\nContent-Type: application/json\r\n" + a.headers + "Content-Length: "
                 + QByteArray::number(a.body.size()) + "\r\n\r\n" + a.body);
    }
    static QString translated(const QString &t)
    {
        static const QHash<QString, QString> known = {{"Das Haus ist alt.", "The house is old."}, {"Haus", "house"},
                                                      {"The house is old.", "Das Haus ist alt."}, {"Die Farbe ist grau.", "The colour is grey."}};
        return known.value(t, QStringLiteral("<%1>").arg(t));
    }
};

bool write(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

} // namespace

class DeepLTests : public QObject
{
    Q_OBJECT
private:
    QTemporaryDir m_data, m_files;
    FakeHost *m_host = nullptr;
    TranslateTool *m_tool = nullptr;
    LockingEngine m_engine;
    Server *m_server = nullptr;
    QString m_shots;

    static QString key(const char *name) { return QStringLiteral("translation-proofreading/") + QLatin1String(name); }
    void install(const QString &id)
    {
        for (const CatalogFile &f : m_tool->store()->model(id)->files)
            QVERIFY(write(m_tool->store()->filePath(id, f.name), QByteArray(int(f.size), 'x')));
        QVERIFY(write(m_tool->store()->filePath(id, QStringLiteral("checked.txt")), "checked\n"));
    }
    void switchOn(const QString &k)
    {
        QString error;
        QVERIFY(m_tool->setDeepLKey(k, &error));
        m_host->settings.insert(key("deepl"), true);
        m_host->secretReads = 0;
    }
    std::unique_ptr<Panel> panel(Panel::Place place = Panel::Place::Inspector)
    {
        // (the inspector's panel as the program asks for it: the tool knows it)
        std::unique_ptr<Panel> p(place == Panel::Place::Window ? new Panel(m_tool, place, nullptr)
                                                               : qobject_cast<Panel *>(m_tool->createInspectorTab(TranslateTool::kTab, nullptr)));
        p->resize(place == Panel::Place::Window ? QSize(1000, 640) : QSize(340, 1000));
        p->show();
        return p;
    }
    static void typeInto(Panel &p, const QString &text)   // as the writer does: a pause follows
    {
        p.input()->replaceAll(text);
    }
    static QString out(Panel &p) { return p.output()->toPlainText(); }
    void shot(QWidget *w, const QString &name)
    {
        QDir().mkpath(m_shots);
        QPixmap pm(w->size() * 2);
        pm.setDevicePixelRatio(2);
        w->render(&pm);
        pm.save(m_shots + QLatin1Char('/') + name + QStringLiteral(".png"));
    }
    // the next message window: presses the button with this object name (or Cancel) and keeps its text
    void answerBox(const QString &button, QString *text = nullptr)
    {
        QTimer::singleShot(0, this, [=] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(box);
            if (text)
                *text = box->text() + QLatin1Char('\n') + box->informativeText();
            if (auto *b = box->findChild<QPushButton *>(button))
                b->click();
            else if (box->button(QMessageBox::Cancel))
                box->button(QMessageBox::Cancel)->click();
            else
                box->accept();
        });
    }

private slots:
    void initTestCase()
    {
        QLocale::setDefault(QLocale::c());
        m_shots = qEnvironmentVariable("TP_SHOTS", QStringLiteral(TP_BUILD_DIR "/screenshots"));
        auto model = [](const QString &id, const QString &title, const QStringList &kinds) {
            QJsonObject o{{"id", id}, {"title", title}, {"kinds", QJsonArray::fromStringList(kinds)}, {"type", "chat"}, {"license", "x"},
                          {"licenseUrl", "https://example.invalid"}, {"credit", title}, {"release", "models-2"}, {"memoryMB", 10}, {"sizeMB", 1},
                          {"tokenizer", QJsonObject{{"type", "bpe"}, {"file", "tokenizer.json"}}}};
            o["files"] = QJsonArray{QJsonObject{{"name", "model.bin"}, {"asset", id + "--model.bin"}, {"size", 4}, {"sha256", "0"}}};
            return o;
        };
        const QJsonObject root{{"format", 2}, {"release", "models-2"},
                               {"models", QJsonArray{model("qwen3-1.7b", "Qwen3 1.7B", {"corrector", "translator"}),
                                                     model("qwen3-4b", "Qwen3 4B", {"corrector", "translator"})}}};
        QVERIFY(write(m_files.path() + QStringLiteral("/catalog.json"), QJsonDocument(root).toJson()));
        qputenv("TP_TEST_CATALOG", QFile::encodeName(m_files.path() + QStringLiteral("/catalog.json")));
        m_server = new Server;
        qputenv("TP_TEST_DEEPL_URL", m_server->url().toLatin1());
        qputenv("no_proxy", "127.0.0.1,localhost");
        m_host = new FakeHost(QStringLiteral(TP_BUILD_DIR "/addon/translation-proofreading"), m_data.path());
        m_host->version = 170;
        m_tool = new TranslateTool;
        m_tool->setHost(m_host);
        m_tool->setEngineForTest(&m_engine);
        m_engine.answerFor = [](const QString &, const QString &system, const QString &text) {
            return system.contains(QLatin1String("proofreader")) ? QString(text).replace(QLatin1String("Their was"), QLatin1String("There was"))
                                                                 : QStringLiteral("local: %1").arg(text);
        };
        QCoreApplication::processEvents();
    }
    void cleanupTestCase()
    {
        m_tool->jobs()->shutdown(3000);
        delete m_tool;
        delete m_host;
        delete m_server;
    }
    void init()
    {
        m_tool->jobs()->cancelAll();
        m_tool->jobs()->waitIdle(5000);
        m_host->version = 170;
        m_host->secretProblem.clear();
        m_host->secretCanceled = false;
        m_tool->setDeepLKey(QString(), nullptr);
        m_host->secrets.clear();
        m_host->settings.clear();
        m_host->settings.insert(key("typingPause"), 100);
        m_host->secretReads = 0;
        m_host->view = {};
        m_host->editor->clear();
        m_engine.clearCalls();
        m_server->requests.clear();
        m_server->answers.clear();
        m_server->silent = false;
        install(QStringLiteral("qwen3-1.7b"));
    }
    // whatever a check did: the key is in the key store and nowhere else
    void cleanup()
    {
        for (auto it = m_host->settings.cbegin(); it != m_host->settings.cend(); ++it)
            QVERIFY2(!it.value().toString().contains(QLatin1String("5555")) && !it.value().toString().contains(QLatin1String("eeee")), qPrintable(it.key()));
    }

    // ------------------------------------------------------------------ off

    void offAtTheStartAndEverythingStaysOnThisComputer()
    {
        auto p = panel();
        QVERIFY(!m_tool->deepLOn() && !p->onlineStrip()->isVisible());
        typeInto(*p, QStringLiteral("Das Haus ist alt."));
        QTRY_COMPARE(out(*p), QStringLiteral("local: Das Haus ist alt."));
        p->translateOnline();   // (nothing to do while it is off)
        QTest::qWait(150);
        QVERIFY(m_server->requests.isEmpty());
    }

    void aProgramThatCannotKeepAKeyHasNoDeepL()
    {
        m_host->version = 160;
        m_host->settings.insert(key("deepl"), true);
        QVERIFY(!m_tool->deepLOn());
        QWidget parent;
        OptionsPage page(m_tool, &parent);
        QVERIFY(!page.widget()->findChild<QWidget *>(QStringLiteral("tpDeepL")));
        page.apply();
        QCOMPARE(m_host->settings.value(key("deepl")).toBool(), true);   // (left alone)
    }

    // ------------------------------------------------------------------ what is sent, and when

    void theServerAndTheRequest()
    {
        const QByteArray server = qgetenv("TP_TEST_DEEPL_URL");
        qunsetenv("TP_TEST_DEEPL_URL");
        QCOMPARE(deepLServer().toString(), QStringLiteral("https://api.deepl.com"));
        const QNetworkRequest q = DeepL::request(kPaid, QStringLiteral("/v2/translate"));
        qputenv("TP_TEST_DEEPL_URL", server);
        QCOMPARE(q.url().toString(), QStringLiteral("https://api.deepl.com/v2/translate"));   // (the key is not part of it)
        QCOMPARE(q.rawHeader("Authorization"), QByteArray("DeepL-Auth-Key ") + kPaid.toLatin1());
        QCOMPARE(q.attribute(QNetworkRequest::RedirectPolicyAttribute).toInt(), int(QNetworkRequest::ManualRedirectPolicy));
        QVERIFY(usableDeepLKey(kPaid) && usableDeepLKey(QStringLiteral(" %1 ").arg(kPaid)));
        QVERIFY(!usableDeepLKey(QString()) && !usableDeepLKey(QStringLiteral("too short")) && !usableDeepLKey(kPaid + QStringLiteral("\nX: y")));
        // a key of the free plan is not taken, however it is typed
        for (const QString &k : {kFree, QStringLiteral(" %1 ").arg(kFree), kFree.toUpper()})
            QVERIFY(isFreeDeepLKey(k) && !usableDeepLKey(k));
        QVERIFY(!isFreeDeepLKey(kPaid));

        OnlineTranslator::Job job;
        job.texts = QStringList{QStringLiteral("Größe \"A\""), QStringLiteral("b")};
        job.from = QStringLiteral("de");
        job.to = QStringLiteral("en");
        job.tone = QStringLiteral("novel");
        QJsonObject o = QJsonDocument::fromJson(DeepL::body(job)).object();
        QCOMPARE(o.value(QStringLiteral("text")).toArray().at(0).toString(), QStringLiteral("Größe \"A\""));
        QCOMPARE(o.value(QStringLiteral("source_lang")).toString(), QStringLiteral("DE"));
        QCOMPARE(o.value(QStringLiteral("target_lang")).toString(), QStringLiteral("EN-US"));
        QVERIFY(!o.contains(QStringLiteral("formality")) && !o.contains(QStringLiteral("context")));
        job.from = QStringLiteral("en");
        job.to = QStringLiteral("de");
        job.tone = QStringLiteral("formal");
        job.context = QStringLiteral("c");
        o = QJsonDocument::fromJson(DeepL::body(job)).object();
        QCOMPARE(o.value(QStringLiteral("source_lang")).toString(), QStringLiteral("EN"));
        QCOMPARE(o.value(QStringLiteral("target_lang")).toString(), QStringLiteral("DE"));
        QCOMPARE(o.value(QStringLiteral("formality")).toString(), QStringLiteral("prefer_more"));
        QCOMPARE(o.value(QStringLiteral("context")).toString(), QStringLiteral("c"));
        job.tone = QStringLiteral("informal");
        QCOMPARE(QJsonDocument::fromJson(DeepL::body(job)).object().value(QStringLiteral("formality")).toString(), QStringLiteral("prefer_less"));
    }

    void nothingIsSentBeforeTheWriterPressesTheButton()
    {
        switchOn(kPaid);
        auto p = panel();
        QVERIFY(p->onlineStrip()->isVisible());
        QVERIFY(p->findChild<QLabel *>(QStringLiteral("tpOnlineName"))->text().contains(QStringLiteral("DeepL (online)")));
        QVERIFY(!p->sendButton()->isEnabled());   // no text
        typeInto(*p, QStringLiteral("Das Haus ist alt."));
        QTRY_VERIFY(p->isHeld() && !p->isBusy());
        QVERIFY2(p->status().contains(QStringLiteral("Not sent yet (17 characters)")), qPrintable(p->status()));
        QVERIFY(p->sendButton()->isEnabled() && !p->copyButton()->isEnabled() && !p->backButton()->isEnabled());
        // other settings, the options closed: still nothing
        p->chooseTone(QStringLiteral("formal"));
        p->chooseContext(false);
        m_tool->settingsApplied();
        p->runNow();
        QTRY_VERIFY(p->isHeld() && !p->isBusy());
        QTest::qWait(200);
        QCOMPARE(m_server->requests.size(), 0);
        QCOMPARE(m_host->secretReads, 0);         // nor is the key asked for
        QVERIFY(m_engine.calls().isEmpty());      // and no model of this computer works on it
        // the button
        p->sendButton()->click();
        QTRY_COMPARE(out(*p), QStringLiteral("The house is old."));
        QCOMPARE(m_server->requests.size(), 1);
        const Server::Request r = m_server->requests.first();
        QCOMPARE(r.method + ' ' + r.path, QByteArray("POST /v2/translate"));
        QCOMPARE(r.authorization, QByteArray("DeepL-Auth-Key ") + kPaid.toLatin1());
        QCOMPARE(r.body.value(QStringLiteral("text")).toArray(), QJsonArray{QStringLiteral("Das Haus ist alt.")});
        QCOMPARE(r.body.value(QStringLiteral("formality")).toString(), QStringLiteral("prefer_more"));
        QVERIFY(p->status().contains(QStringLiteral("Translated by DeepL")) && p->status().contains(QStringLiteral("17 characters sent")));
        QVERIFY(p->findChild<QLabel *>(QStringLiteral("tpNotes"))->text().contains(QStringLiteral("Translated by DeepL (online)")));
        QVERIFY(p->copyButton()->isEnabled() && !p->isHeld());
    }

    void aResultStaysForItsTextAndOnlyChangedParagraphsGoAgain()
    {
        switchOn(kPaid);
        auto p = panel();
        const QString text = QStringLiteral("Das Haus ist alt.\n\nDer Weg war lang.\nEr ging nach Hause.");
        typeInto(*p, text);
        p->translateOnline();
        QTRY_VERIFY(p->hasResult() && !p->isBusy());
        QCOMPARE(out(*p), QStringLiteral("The house is old.\n\n<Der Weg war lang.>\n<Er ging nach Hause.>"));
        QCOMPARE(m_server->requests.size(), 1);
        // typed and taken back: the result is this text's again
        typeInto(*p, text + QStringLiteral(" Ja."));
        QTRY_VERIFY(p->isHeld() && !p->isBusy());
        QVERIFY(!p->copyButton()->isEnabled());
        p->input()->undo();
        QTRY_VERIFY(!p->isHeld() && !p->runPending() && !p->isBusy());
        QVERIFY(p->copyButton()->isEnabled() && p->status().contains(QStringLiteral("Translated by DeepL")));
        // the last paragraph changes: it goes alone
        typeInto(*p, text + QStringLiteral(" Ja."));
        p->translateOnline();
        QTRY_VERIFY(!p->isBusy());
        QCOMPARE(m_server->requests.size(), 2);
        QCOMPARE(m_server->requests.last().body.value(QStringLiteral("text")).toArray(), QJsonArray{QStringLiteral("Er ging nach Hause. Ja.")});
        QVERIFY(m_server->requests.last().body.value(QStringLiteral("context")).toString().contains(QStringLiteral("Der Weg war lang.")));
        QVERIFY(out(*p).startsWith(QStringLiteral("The house is old.")) && out(*p).endsWith(QStringLiteral("<Er ging nach Hause. Ja.>")));
        // the same once more: nothing goes
        p->translateOnline();
        QTRY_VERIFY(!p->isBusy());
        QCOMPARE(m_server->requests.size(), 2);
        QVERIFY2(p->status().contains(QStringLiteral("Nothing new")), qPrintable(p->status()));
    }

    void theTextAroundGoesAlongOnlyWithContext()
    {
        switchOn(kPaid);
        const QString story = QStringLiteral("Die Lampe stand auf dem Tisch. Sie war alt. Niemand sah hin.");
        QTextEdit editor;
        editor.setPlainText(story);
        m_host->view.text = &editor;
        auto p = panel();
        p->chooseContext(false);
        typeInto(*p, QStringLiteral("Sie war alt."));
        p->translateOnline();
        QTRY_VERIFY(p->hasResult() && !p->isBusy());
        QVERIFY(!m_server->requests.last().body.contains(QStringLiteral("context")));
        QVERIFY(p->contextBox()->isEnabled() && !p->styleBox()->isEnabled());
        p->chooseContext(true);
        QTRY_VERIFY(p->isHeld() && !p->isBusy());
        p->translateOnline();
        QTRY_VERIFY(!p->isBusy());
        QCOMPARE(m_server->requests.size(), 2);
        const QString context = m_server->requests.last().body.value(QStringLiteral("context")).toString();
        QVERIFY2(context.contains(QStringLiteral("Die Lampe stand")) && context.contains(QStringLiteral("Niemand sah hin.")), qPrintable(context));
        QCOMPARE(m_server->requests.last().body.value(QStringLiteral("text")).toArray(), QJsonArray{QStringLiteral("Sie war alt.")});
        m_host->view = {};
    }

    void aLongTextGoesInRequestsThatDeepLTakes()
    {
        switchOn(kPaid);
        auto p = panel();
        QStringList paragraphs;
        for (int i = 0; i < 90; ++i)
            paragraphs << QStringLiteral("Absatz %1 über die Größe: %2").arg(i).arg(QStringLiteral("äöü \"Wörter\" ").repeated(45)).trimmed();
        typeInto(*p, paragraphs.join(QLatin1Char('\n')));
        p->translateOnline();
        QTRY_VERIFY_WITH_TIMEOUT(p->hasResult() && !p->isBusy(), 20000);
        QVERIFY(m_server->requests.size() >= 3);
        for (const Server::Request &r : m_server->requests)
            QVERIFY2(r.bytes < 120 * 1024, qPrintable(QString::number(r.bytes)));
        const QStringList lines = out(*p).split(QLatin1Char('\n'));
        QCOMPARE(lines.size(), 90);
        for (int i = 0; i < 90; ++i)
            QVERIFY(lines.at(i).startsWith(QStringLiteral("<Absatz %1 ").arg(i)));
    }

    void proofreadingStaysOnThisComputer()
    {
        switchOn(kPaid);
        auto p = panel();
        typeInto(*p, QStringLiteral("Their was no answer in the old house."));   // English, and the output language is English
        QTRY_COMPARE(out(*p), QStringLiteral("There was no answer in the old house."));
        p->translateOnline();
        QTRY_VERIFY(!p->isBusy());
        QCOMPARE(m_server->requests.size(), 0);
        QVERIFY2(p->notes().join(QLatin1Char(' ')).contains(QStringLiteral("nothing was sent")), qPrintable(p->notes().join(QLatin1Char(' '))));
        p->chooseTask(QStringLiteral("proofread"));
        QVERIFY(!p->sendButton()->isEnabled());
    }

    void withoutAnyModelDeepLTranslatesAndProofreadingSaysWhatItNeeds()
    {
        QDir(m_tool->store()->modelsDir()).removeRecursively();
        switchOn(kPaid);
        auto p = panel();
        QVERIFY(!p->findChild<QWidget *>(QStringLiteral("tpNotice"))->isVisible());
        typeInto(*p, QStringLiteral("Das Haus ist alt."));
        p->translateOnline();
        QTRY_COMPARE(out(*p), QStringLiteral("The house is old."));
        p->chooseTask(QStringLiteral("proofread"));
        QTRY_VERIFY2(p->status().contains(QStringLiteral("Proofreading needs Qwen3")), qPrintable(p->status()));
        QVERIFY(!p->copyButton()->isEnabled() || p->resultText() == QStringLiteral("The house is old."));
    }

    void aSingleWord()
    {
        switchOn(kPaid);
        auto p = panel();
        typeInto(*p, QStringLiteral("Haus"));
        p->chooseInLanguage(QStringLiteral("de"));
        QTRY_VERIFY(p->isHeld() && !p->isBusy());
        QCOMPARE(m_server->requests.size(), 0);
        QVERIFY(p->status().contains(QStringLiteral("Not sent yet (4 characters)")));
        p->translateOnline();
        QTRY_COMPARE(p->resultText(), QStringLiteral("house"));
        QVERIFY(!p->outcome().info.classes.isEmpty());   // with the lists of the English word, from this computer
        QCOMPARE(m_server->requests.size(), 1);
    }

    void theRulesApplyToDeepLsTextToo()
    {
        switchOn(kPaid);
        auto p = panel();
        typeInto(*p, QStringLiteral("Die Farbe ist grau."));
        p->translateOnline();
        QTRY_COMPARE(out(*p), QStringLiteral("The color is gray."));
    }

    void translateBackIsSentToo()
    {
        switchOn(kPaid);
        auto p = panel();
        typeInto(*p, QStringLiteral("Das Haus ist alt."));
        p->translateOnline();
        QTRY_VERIFY(p->backButton()->isEnabled());
        p->translateBack();
        QTRY_COMPARE(out(*p), QStringLiteral("Das Haus ist alt."));
        QCOMPARE(m_server->requests.size(), 2);
        QCOMPARE(m_server->requests.last().body.value(QStringLiteral("target_lang")).toString(), QStringLiteral("DE"));
    }

    void aClickOnAWordSaysThatThereAreNoOthers()
    {
        switchOn(kPaid);
        auto p = panel();
        typeInto(*p, QStringLiteral("Das Haus ist alt."));
        p->translateOnline();
        QTRY_VERIFY(p->copyButton()->isEnabled());
        QSignalSpy shown(p.get(), &Panel::otherWordsShown);
        emit p->output()->wordClicked(5, p->mapToGlobal(QPoint(10, 10)));
        QCOMPARE(shown.size(), 1);
        auto *menu = p->findChild<QMenu *>(QStringLiteral("tpWordMenu"));
        QVERIFY(menu && menu->actions().size() == 1 && !menu->actions().first()->isEnabled());
        menu->close();
        QVERIFY(m_engine.calls().isEmpty());
        QCOMPARE(m_server->requests.size(), 1);
    }

    // ------------------------------------------------------------------ when something goes wrong

    void whatTheWriterReads_data()
    {
        QTest::addColumn<int>("status");
        QTest::addColumn<QString>("text");
        QTest::addColumn<int>("tries");
        QTest::newRow("key") << 403 << QStringLiteral("does not accept the key") << 1;
        QTest::newRow("used up") << 456 << QStringLiteral("used up") << 1;
        QTest::newRow("too long") << 413 << QStringLiteral("too long") << 1;
        QTest::newRow("bad request") << 400 << QStringLiteral("error 400") << 1;
        QTest::newRow("elsewhere") << 302 << QStringLiteral("error 302") << 1;
        QTest::newRow("busy") << 429 << QStringLiteral("busy") << 4;
        QTest::newRow("broken") << 200 << QStringLiteral("could not be read") << 1;
    }
    void whatTheWriterReads()
    {
        QFETCH(int, status);
        QFETCH(QString, text);
        QFETCH(int, tries);
        switchOn(kPaid);
        // (the server names the key: what it says is not shown)
        for (int i = 0; i < 4; ++i)
            m_server->answers << Server::Answer{status, status == 302 ? "Location: " + m_server->url().toLatin1() + "/v2/other\r\n" : QByteArray("Retry-After: 1\r\n"),
                                                "{\"message\":\"" + kPaid.toLatin1() + "\"}"};
        auto p = panel();
        typeInto(*p, QStringLiteral("Das Haus ist alt."));
        p->translateOnline();
        QTRY_VERIFY2_WITH_TIMEOUT(!p->isBusy() && p->status().contains(text), qPrintable(p->status()), 8000);
        QCOMPARE(m_server->requests.size(), tries);
        QVERIFY(!p->status().contains(kPaid) && !p->copyButton()->isEnabled() && p->sendButton()->isEnabled());
        QCOMPARE(p->inputText(), QStringLiteral("Das Haus ist alt."));
        // and the next try works
        m_server->answers.clear();
        p->translateOnline();
        QTRY_COMPARE(out(*p), QStringLiteral("The house is old."));
    }

    void aServerThatIsBusyForAMomentIsAskedAgain()
    {
        switchOn(kPaid);
        m_server->answers << Server::Answer{503, QByteArray(), "x"};
        auto p = panel();
        typeInto(*p, QStringLiteral("Das Haus ist alt."));
        p->translateOnline();
        QTRY_COMPARE(out(*p), QStringLiteral("The house is old."));
        QCOMPARE(m_server->requests.size(), 2);
    }

    void noConnection()
    {
        switchOn(kPaid);
        const QByteArray server = qgetenv("TP_TEST_DEEPL_URL");
        qputenv("TP_TEST_DEEPL_URL", "http://127.0.0.1:1");
        auto p = panel();
        typeInto(*p, QStringLiteral("Das Haus ist alt."));
        p->translateOnline();
        const bool said = QTest::qWaitFor([&] { return !p->isBusy() && p->status().contains(QStringLiteral("cannot be reached")); }, 5000);
        qputenv("TP_TEST_DEEPL_URL", server);
        QVERIFY2(said, qPrintable(p->status()));
        QVERIFY(DeepL::problem(0, QNetworkReply::SslHandshakeFailedError).contains(QStringLiteral("secure")));
        QVERIFY(DeepL::problem(0, QNetworkReply::OperationCanceledError).contains(QStringLiteral("in time")));
    }

    void stopLetsGoOfTheConnectionAtOnce()
    {
        switchOn(kPaid);
        m_server->silent = true;
        auto p = panel();
        typeInto(*p, QStringLiteral("Das Haus ist alt."));
        p->translateOnline();
        QTRY_COMPARE(m_server->requests.size(), 1);
        QVERIFY(p->stopButton()->isEnabled() && !p->sendButton()->isEnabled());
        p->stop();
        QVERIFY(m_tool->jobs()->waitIdle(1000));
        QCOMPARE(p->status(), QStringLiteral("Stopped."));
        QVERIFY(!p->hasResult());
        // the program closes while DeepL is slow: no longer than a moment
        TranslateTool other;
        other.setHost(m_host);
        auto slow = std::make_unique<Panel>(&other, Panel::Place::Inspector, nullptr);
        slow->setInput(QStringLiteral("Das Haus ist alt."));
        slow->translateOnline();
        QTRY_COMPARE(m_server->requests.size(), 2);
        QElapsedTimer t;
        t.start();
        other.shutdown();
        QVERIFY2(t.elapsed() < 1000, qPrintable(QString::number(t.elapsed())));
    }

    // ------------------------------------------------------------------ the key

    void theKeyCannotBeRead()
    {
        switchOn(kPaid);
        TranslateTool fresh;   // (the next start of the program: the key is not in memory)
        fresh.setHost(m_host);
        Panel p(&fresh, Panel::Place::Inspector, nullptr);
        m_host->secretProblem = QStringLiteral("the wallet is closed");
        p.setInput(QStringLiteral("Das Haus ist alt."));
        p.translateOnline();
        QTRY_VERIFY2(p.status().contains(QStringLiteral("the wallet is closed")), qPrintable(p.status()));
        QCOMPARE(m_server->requests.size(), 0);
        m_host->secretProblem.clear();
        p.translateOnline();
        QTRY_VERIFY(!p.isBusy() && p.resultText() == QStringLiteral("The house is old."));
        fresh.jobs()->shutdown(1000);
    }

    // The writer's decision of 2026-12-23: keys of paid plans only. A free one is neither kept nor sent, whichever way it comes.
    void aFreeKeyIsRefused()
    {
        QString error;
        QVERIFY(!m_tool->setDeepLKey(kFree, &error));
        QVERIFY2(error.contains(QStringLiteral("paid")), qPrintable(error));
        QVERIFY(!m_tool->hasDeepLKey() && m_host->secrets.isEmpty());
        // one that is in the key store all the same (put there by something else)
        m_host->secrets.insert(key("deepl"), kFree);
        m_host->settings.insert(key("deeplKey"), true);
        m_host->settings.insert(key("deepl"), true);
        m_tool->settingsApplied();
        auto p = panel();
        typeInto(*p, QStringLiteral("Das Haus ist alt."));
        p->translateOnline();
        QTRY_VERIFY2(p->status().contains(QStringLiteral("paid")), qPrintable(p->status()));
        QVERIFY(!p->status().contains(kFree) && !p->isBusy());
        QCOMPARE(m_server->requests.size(), 0);
    }

    void theOptions()
    {
        QWidget parent;
        parent.resize(760, 900);
        OptionsPage page(m_tool, &parent);
        QWidget *w = page.widget();
        auto *on = w->findChild<QCheckBox *>(QStringLiteral("tpDeepLOn"));
        auto *edit = w->findChild<QLineEdit *>(QStringLiteral("tpDeepLKey"));
        auto *state = w->findChild<QLabel *>(QStringLiteral("tpDeepLState"));
        auto *warning = w->findChild<QLabel *>(QStringLiteral("tpDeepLRefused"));
        auto *checkKey = w->findChild<QPushButton *>(QStringLiteral("tpDeepLCheck"));
        auto *remove = w->findChild<QPushButton *>(QStringLiteral("tpDeepLRemove"));
        auto *note = w->findChild<QLabel *>(QStringLiteral("aiNote"));
        QVERIFY(on && edit && state && warning && checkKey && remove && note);
        QVERIFY(w->findChild<QLabel *>(QStringLiteral("tpDeepLWhat"))->text().contains(QStringLiteral("leaves this computer")));
        // off, no key: what kind of key it takes
        QVERIFY(!on->isChecked() && !on->isEnabled() && !checkKey->isEnabled() && !remove->isEnabled());
        QVERIFY(warning->isHidden() && state->text().contains(QStringLiteral("paid DeepL API plan")) && state->text().contains(QStringLiteral("not accepted")));
        QCOMPARE(edit->echoMode(), QLineEdit::Password);
        QCOMPARE(note->text(), QStringLiteral("Made by an AI model on this computer."));
        edit->setText(QStringLiteral("nonsense"));
        QVERIFY(!on->isEnabled() && state->text().contains(QStringLiteral("not a key")));
        QVERIFY(warning->isHidden());
        // a key of the free plan: refused, with the reason; it cannot be switched on, checked or kept
        edit->setText(kFree);
        QVERIFY(!on->isEnabled() && !checkKey->isEnabled() && state->text().contains(QStringLiteral("free plan")));
        QVERIFY(!warning->isHidden() && warning->text().contains(QStringLiteral("not accepted")) && warning->text().contains(QStringLiteral("train")));
        page.apply();
        QVERIFY(m_host->secrets.isEmpty() && !m_tool->hasDeepLKey() && !m_tool->deepLOn());
        QCOMPARE(m_server->requests.size(), 0);
        // a paid plan's key: asked, with what it means
        edit->setText(kPaid);
        QVERIFY(on->isEnabled() && warning->isHidden() && state->text().contains(QStringLiteral("paid plan")));
        QString asked;
        answerBox(QString(), &asked);
        on->click();
        QVERIFY(!on->isChecked());   // canceled
        QVERIFY2(asked.contains(QStringLiteral("leave this computer")) && asked.contains(QStringLiteral("paid plan")) && asked.contains(QStringLiteral("charges")),
                 qPrintable(asked));
        answerBox(QStringLiteral("tpDeepLYes"));
        on->click();
        QVERIFY(on->isChecked() && note->text().contains(QStringLiteral("DeepL (online)")));
        QVERIFY(!m_tool->deepLOn() && m_host->secrets.isEmpty());   // nothing before Apply
        // the check asks for the characters used, with no text
        checkKey->click();
        QTRY_VERIFY2(state->text().contains(QStringLiteral("12345 of 1000000")), qPrintable(state->text()));
        QCOMPARE(m_server->requests.last().method + ' ' + m_server->requests.last().path, QByteArray("GET /v2/usage"));
        QVERIFY(m_server->requests.last().body.isEmpty());
        page.apply();
        QVERIFY(m_tool->deepLOn() && m_tool->hasDeepLKey());
        QCOMPARE(m_host->secrets.value(key("deepl")), kPaid);
        QVERIFY(edit->text().isEmpty() && !edit->placeholderText().isEmpty());
        // a wrong key
        m_server->answers << Server::Answer{403, QByteArray(), "{}"};
        checkKey->click();
        QTRY_VERIFY(state->text().contains(QStringLiteral("does not accept the key")));
        // another paid plan's key in its place, with no limit of characters
        edit->setText(kOther);
        checkKey->click();
        QTRY_VERIFY2(state->text().contains(QStringLiteral("777 characters used")), qPrintable(state->text()));
        page.apply();
        QCOMPARE(m_host->secrets.value(key("deepl")), kOther);
        QVERIFY(m_tool->deepLOn());
        // a free one typed while it is on: said, and the key that is there stays in use
        edit->setText(kFree);
        QVERIFY(!warning->isHidden());
        page.apply();
        QCOMPARE(m_host->secrets.value(key("deepl")), kOther);
        QVERIFY(m_tool->deepLOn() && on->isChecked());
        edit->clear();
        QVERIFY(warning->isHidden());
        // removed
        remove->click();
        QVERIFY(!on->isChecked() && !on->isEnabled());
        QCOMPARE(m_host->secrets.size(), 1);   // (with Apply)
        page.apply();
        QVERIFY(m_host->secrets.isEmpty() && !m_tool->hasDeepLKey() && !m_tool->deepLOn());
    }

    void aKeyThatCannotBeKept()
    {
        QWidget parent;
        OptionsPage page(m_tool, &parent);
        QWidget *w = page.widget();
        auto *on = w->findChild<QCheckBox *>(QStringLiteral("tpDeepLOn"));
        auto *edit = w->findChild<QLineEdit *>(QStringLiteral("tpDeepLKey"));
        edit->setText(kPaid);
        answerBox(QStringLiteral("tpDeepLYes"));
        on->click();
        // the question where to keep it was canceled: no key, so not on
        m_host->secretCanceled = true;
        page.apply();
        QVERIFY(!m_tool->hasDeepLKey() && !m_tool->deepLOn());
        QCOMPARE(edit->text(), kPaid);   // (it can be tried again)
        // no safe place: said, and known until the program closes
        m_host->secretCanceled = false;
        m_host->secretProblem = QStringLiteral("no key store");
        answerBox(QStringLiteral("tpDeepLYes"));
        on->click();
        QString said;
        answerBox(QString(), &said);
        page.apply();
        QVERIFY2(said.contains(QStringLiteral("no key store")) && said.contains(QStringLiteral("until you close")), qPrintable(said));
        QVERIFY(m_tool->hasDeepLKey() && m_tool->deepLOn());
        QVERIFY(m_host->secrets.isEmpty() && !m_host->settings.value(key("deeplKey")).toBool());
    }

    // ------------------------------------------------------------------ in the window

    void turnOffAndMoveToTheWindow()
    {
        switchOn(kPaid);
        auto p = panel();
        QVERIFY(p->onlineText()->text().contains(QStringLiteral("Not on this computer")));
        typeInto(*p, QStringLiteral("Das Haus ist alt."));
        p->translateOnline();
        QTRY_VERIFY(p->copyButton()->isEnabled());
        auto w = panel(Panel::Place::Window);
        w->takeOver(p.get());
        QVERIFY(w->onlineStrip()->isVisible() && w->copyButton()->isEnabled() && !w->isHeld());
        QCOMPARE(out(*w), QStringLiteral("The house is old."));
        QCOMPARE(m_server->requests.size(), 1);
        p->onlineOffButton()->click();
        QVERIFY(!m_tool->deepLOn() && !p->onlineStrip()->isVisible());
        QTRY_COMPARE(out(*p), QStringLiteral("local: Das Haus ist alt."));
        QCOMPARE(m_server->requests.size(), 1);
        QVERIFY(m_tool->hasDeepLKey());   // the key stays
    }

    void pictures()
    {
        const QString text = QStringLiteral("Das Haus ist alt.\nDie Farbe ist grau.");
        for (const QString &lang : {QStringLiteral("en"), QStringLiteral("de")}) {
            qputenv("QB_LANGUAGE", lang.toLatin1());
            TranslateTool tool;
            tool.setHost(m_host);
            tool.setEngineForTest(&m_engine);
            QString error;
            tool.setDeepLKey(kPaid, &error);
            m_host->settings.insert(key("deepl"), true);
            QWidget parent;
            OptionsPage page(&tool, &parent);
            page.widget()->setParent(nullptr);
            page.widget()->resize(760, page.widget()->sizeHint().height());
            page.widget()->show();
            shot(page.widget(), QStringLiteral("deepl-options-") + lang);
            page.widget()->findChild<QLineEdit *>(QStringLiteral("tpDeepLKey"))->setText(kFree);
            shot(page.widget(), QStringLiteral("deepl-refused-") + lang);
            tool.setDeepLKey(QString(), &error);
            page.widget()->findChild<QLineEdit *>(QStringLiteral("tpDeepLKey"))->clear();
            Panel p(&tool, Panel::Place::Inspector, nullptr);
            tool.setDeepLKey(kPaid, &error);
            tool.settingsApplied();
            p.reloadSettings();
            p.resize(330, 900);
            p.show();
            p.input()->replaceAll(text);
            QTRY_VERIFY(p.isHeld() && !p.isBusy());
            shot(&p, QStringLiteral("deepl-held-") + lang);
            p.translateOnline();
            QTRY_VERIFY(!p.isBusy() && p.copyButton()->isEnabled());
            QVERIFY(p.notes().contains(lang == QLatin1String("de") ? QStringLiteral("Amerikanische Schreibweise: colour \u2192 color")
                                                                    : QStringLiteral("American spelling: colour \u2192 color")));
            shot(&p, QStringLiteral("deepl-inspector-") + lang);
            Panel w(&tool, Panel::Place::Window, nullptr);
            w.resize(1000, 640);
            w.takeOver(&p);
            w.reloadSettings();
            w.show();
            QTest::qWait(50);
            shot(&w, QStringLiteral("deepl-window-") + lang);
            // the texts of the work itself speak the program's language too (up to 2.0 they were English in a German program)
            w.input()->replaceAll(QStringLiteral("This is the old house and nobody lives there."));
            w.translateOnline();
            const bool german = lang == QLatin1String("de");
            const QString said = german ? QStringLiteral("An DeepL wurde nichts gesendet") : QStringLiteral("nothing was sent to DeepL");
            QTRY_VERIFY2(!w.isBusy() && w.notes().join(QLatin1Char(' ')).contains(said), qPrintable(w.notes().join(QLatin1Char(' '))));
            QVERIFY(p.sendButton()->text() == (german ? QStringLiteral("Mit DeepL übersetzen") : QStringLiteral("Translate with DeepL")));
            QVERIFY(DeepL::problem(456, 0).contains(german ? QStringLiteral("aufgebraucht") : QStringLiteral("used up")));
            tool.jobs()->shutdown(1000);
            page.widget()->hide();
        }
        qunsetenv("QB_LANGUAGE");
    }
};

#ifdef QB_SUITE   // the program's suite "deepl" (tests/CMakeLists.txt): qb_deepl_tests <folder of the pictures>
#include <QStandardPaths>
#include <cstdio>
int main(int argc, char **argv)
{
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("QB_LANGUAGE", "en");
    if (argc > 1)
        qputenv("TP_SHOTS", argv[1]);
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    DeepLTests t;
    const int failures = QTest::qExec(&t, QStringList{QString::fromLocal8Bit(argv[0])});
    std::printf("%d failure(s)\n", failures);
    return failures;
}
#else
QTEST_MAIN(DeepLTests)
#endif
#include "deepl_tests.moc"
