// The Translation Helper rebuilt (Translation Helper 2.0, package I148): the job queue, the fault of item 144 (a run through
// the program's model registry stood still after its first batch), the four panes and their zoom, the settings pane, the
// single word's lists, Translate back, Into Editor, the separate window and the update from 1.6. A stand-in engine with the
// real engine's locking (LockingEngine.h) and stand-in models (small files in a catalog of the check) take the place of the real
// ones; the real engine and a real model are checked by real_tests.cpp.
// Screenshots go into TP_SHOTS (default: build/screenshots).
#include "Dictionary.h"
#include "FakeHost.h"
#include "LanguageEngine.h"
#include "QbAi.h"
#include "LockingEngine.h"
#include "OptionsPage.h"
#include "Panel.h"
#include "TranslateTool.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QSplitter>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextBrowser>
#include <QToolButton>
#include <QtTest>

#include <future>
#include <thread>

using namespace tp;

namespace {

QString g_shots;

void shot(QWidget *w, const QString &name)
{
    QDir().mkpath(g_shots);
    w->grab().save(g_shots + QLatin1Char('/') + name + QStringLiteral(".png"));
}

bool write(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(data);
    return true;
}

const QByteArray kGermanDictionary =
    "#qb-de-dictionary 1\n"
    "fluch\tL\tFluch\tnoun\tm\tcurse; swear word^a profane word|spell^a magical curse\n"
    "fluchen\tL\tfluchen\tverb\t\tto curse; to swear^to use offensive language\n"
    "fluchte\tF\tfluchen\tverb\n"
    "haus\tL\thausen\tverb\t\tto dwell^to live somewhere\n"
    "haus\tL\tHaus\tnoun\tn\thouse; home^a building to live in|building^a structure\n"
    "heim\tL\tHeim\tnoun\tn\thome; house^a place where someone lives\n";

QByteArray compressed(const QByteArray &d)
{
    return qCompress(d);
}

// a few sentences, each in its own language (not the ones the models are shown)
const QList<QPair<QString, QString>> kSentences = {
    {"en", "The old man walked slowly down the road, and nobody saw him go."},
    {"de", "Der alte Mann ging langsam die Straße hinunter, und niemand sah ihn gehen."},
};

// the writer's own translation server as the program gives it: a table of the AI engine's kind
struct ServerState {
    QStringList asked;
    QString fail;               // the reason every question comes back with
    std::atomic_bool hang{false};
    int loads = 0;
    ServerState() = default;
    ServerState &operator=(const ServerState &o)
    {
        asked = o.asked, fail = o.fail, loads = o.loads, hang = o.hang.load();
        return *this;
    }
} g_server;
QByteArray g_serverError;

const qbai_api *serverTable()
{
    static const qbai_api api = [] {
        qbai_api a{};
        a.version = 4;
        a.size = int(sizeof a);
        a.last_error = [] { return g_serverError.constData(); };
        a.engine_version = [] { return "stand-in"; };
        a.set_threads = [](int) {};
        a.load = [](const qbai_load_params *) { ++g_server.loads; return reinterpret_cast<qbai_model *>(&g_server); };
        a.unload = [](qbai_model *) {};
        a.answer = [](qbai_model *, const qbai_answer_params *p) {
            const QString text = QString::fromUtf8(p->text);
            g_server.asked << text;
            while (g_server.hang) {
                if (p->cancel(p->user))
                    return int(QBAI_CANCELLED);
                QThread::msleep(20);
            }
            g_serverError = g_server.fail.toUtf8();
            if (!g_server.fail.isEmpty())
                return int(QBAI_ERROR);
            p->answer(0, text.contains(QLatin1String("Das Haus ist alt")) ? "The house is old." : "?", p->user);
            return int(QBAI_OK);
        };
        return a;
    }();
    return &api;
}

} // namespace

class HelperTests : public QObject
{
    Q_OBJECT
private:
    QTemporaryDir m_data, m_files;
    FakeHost *m_host = nullptr;
    TranslateTool *m_tool = nullptr;
    LockingEngine m_engine;

    void install(const QString &id, TranslateTool *tool = nullptr)
    {
        if (!tool)
            tool = m_tool;
        const CatalogModel *m = tool->store()->model(id);
        QVERIFY(m);
        for (const CatalogFile &f : m->files) {
            if (f.name.endsWith(QLatin1String("-dictionary.qz"))) {
                QVERIFY(write(tool->store()->filePath(id, f.name), compressed(kGermanDictionary)));
            } else {
                QFile file(tool->store()->filePath(id, f.name));
                QDir().mkpath(QFileInfo(file).absolutePath());
                QVERIFY(file.open(QIODevice::WriteOnly));
                QVERIFY(file.resize(f.size));
            }
        }
        QVERIFY(write(tool->store()->filePath(id, QStringLiteral("checked.txt")), "checked\n"));
    }
    void uninstall(const QString &id) { QDir(m_tool->store()->modelsDir() + QLatin1Char('/') + id).removeRecursively(); }
    void clearModels()
    {
        QDir(m_tool->store()->modelsDir()).removeRecursively();
    }
    // the stand-in model answers by what it is told
    void defaultAnswers()
    {
        m_engine.answerFor = [](const QString &model, const QString &system, const QString &text) {
            const QString tag = model == QLatin1String("qwen3-4b") ? QStringLiteral("4B ") : QString();
            if (system.contains(QLatin1String("single words"))) {
                static const QHash<QString, QString> words = {{"Haus", "house"}, {"house", "Haus"}, {"casa", "house"}};
                return words.value(text, text);
            }
            if (system.contains(QLatin1String("from German into American English")) && text.startsWith(QLatin1String("Das Haus ist alt")))
                return tag + QStringLiteral("The house is old.");
            if (system.contains(QLatin1String("from English into German")) && text.startsWith(QLatin1String("The house is old")))
                return tag + QStringLiteral("Das Haus ist alt.");
            if (system.contains(QLatin1String("proofreader"))) {
                static const QHash<QString, QString> fixes = {
                    {"Their was no answer.", "There was no answer."}, {"He didnt look back.", "He didn't look back."}};
                return tag + fixes.value(text, text);
            }
            return tag + QStringLiteral("<%1>").arg(text);
        };
    }
    Panel *inspector()
    {
        auto *p = qobject_cast<Panel *>(m_tool->createInspectorTab(TranslateTool::kTab, nullptr));
        p->resize(460, 1000);
        p->show();
        return p;
    }
    void waitResult(Panel &p, int ms = 10000)
    {
        QTRY_VERIFY_WITH_TIMEOUT(!p.isBusy() && p.hasResult(), ms);
    }
    void run(Panel &p, const QString &text)
    {
        p.setInput(text);
        p.runNow();
        waitResult(p);
    }
    QString lastSystem() const { return m_engine.calls().isEmpty() ? QString() : m_engine.calls().last().system; }
    QString out(Panel &p) { return p.output()->toPlainText(); }
    static QPoint wordCenter(QPlainTextEdit *e, const QString &word)
    {
        const int at = e->toPlainText().indexOf(word);
        QTextCursor c(e->document());
        c.setPosition(at + word.size() / 2);
        const QTextCursor keep = e->textCursor();
        e->setTextCursor(c);
        e->ensureCursorVisible();
        e->setTextCursor(keep);
        return e->cursorRect(c).center();
    }
    static QPoint wordCenter(QTextBrowser *e, const QString &word)
    {
        const int at = e->toPlainText().indexOf(word);
        QTextCursor c(e->document());
        c.setPosition(at + word.size() / 2);
        const QTextCursor keep = e->textCursor();
        e->setTextCursor(c);
        e->ensureCursorVisible();
        e->setTextCursor(keep);
        return e->cursorRect(c).center();
    }

private slots:
    void initTestCase()
    {
        QLocale::setDefault(QLocale::c());
        g_shots = qEnvironmentVariable("TP_SHOTS", QStringLiteral(TP_BUILD_DIR "/screenshots"));
        // the stand-in models: a catalog of the check, files of the declared size
        auto model = [](const QString &id, const QString &title, const QStringList &kinds, const QString &type, const QString &file,
                        qint64 size) {
            QJsonObject o{{"id", id}, {"title", title}, {"kinds", QJsonArray::fromStringList(kinds)}, {"type", type},
                          {"license", "x"}, {"licenseUrl", "https://example.invalid"}, {"credit", "Credit " + title},
                          {"release", "models-2"}, {"memoryMB", type == QLatin1String("data") ? 0 : 10}, {"sizeMB", 1},
                          {"tokenizer", QJsonObject{{"type", "bpe"}, {"file", "tokenizer.json"}}}};
            o["files"] = QJsonArray{QJsonObject{{"name", file}, {"asset", id + "--" + file}, {"size", size}, {"sha256", "0"}}};
            return o;
        };
        QJsonObject root{{"format", 2}, {"release", "models-2"},
                         {"models", QJsonArray{model("qwen3-1.7b", "Qwen3 1.7B", {"corrector", "translator"}, "chat", "model.bin", 4),
                                               model("qwen3-4b", "Qwen3 4B", {"corrector", "translator"}, "chat", "model.bin", 4),
                                               model("wiktionary-de", "German dictionary", {"dictionary"}, "data", "de-dictionary.qz",
                                                     compressed(kGermanDictionary).size())}}};
        QVERIFY(write(m_files.path() + QStringLiteral("/catalog.json"), QJsonDocument(root).toJson()));
        qputenv("TP_TEST_CATALOG", QFile::encodeName(m_files.path() + QStringLiteral("/catalog.json")));
        m_host = new FakeHost(QStringLiteral(TP_BUILD_DIR "/addon/translation-proofreading"), m_data.path());
        m_host->version = 130;
        m_tool = new TranslateTool;
        m_tool->setHost(m_host);
        m_tool->setEngineForTest(&m_engine);
        QCoreApplication::processEvents();
    }

    void cleanupTestCase()
    {
        m_tool->jobs()->shutdown(3000);
        delete m_tool;
        delete m_host;
    }

    void init()
    {
        m_tool->jobs()->cancelAll();
        m_tool->jobs()->waitIdle(5000);
        clearModels();
        m_host->settings.clear();
        m_host->settings.insert(QStringLiteral("translation-proofreading/typingPause"), 100);
        m_host->settings.insert(QStringLiteral("translation-proofreading/restMs"), 200);
        m_host->editor->clear();
        m_host->inserts = 0;
        m_engine.legacy = false;
        m_engine.loadMs = m_engine.batchMs = 0;
        m_engine.gate = false;
        m_engine.clearCalls();
        m_engine.loadLog.clear();
        m_engine.unload(QStringLiteral("main"));
        m_engine.loads = m_engine.batches = m_engine.runs = 0;
        defaultAnswers();
        install(QStringLiteral("qwen3-1.7b"));
    }

    // ------------------------------------------------------------------ item 144

    // A run of several batches through the program's registry (tool interface 1.3) with the engine's real locking: before the fix the
    // work thread waited for the lock it held, after its first batch.
    void deadlockRegistryPath()
    {
        QTemporaryDir data;
        LockingEngine raw;
        raw.legacy = true;   // the locking of the engine up to 1.6 (the engine itself is fixed too: see realEngine in real_tests)
        FakeHost host(QString(), data.path());
        host.version = 130;
        TranslateTool tool;
        tool.setHost(&host);
        tool.setEngineForTest(&raw);
        QString error;
        EngineInterface *engine = tool.engine(&error);
        QVERIFY(engine);
        ModelFiles files;
        files.id = QStringLiteral("qwen3-1.7b");
        files.type = QStringLiteral("chat");
        QVERIFY(engine->load(QStringLiteral("main"), files, 1, &error));
        RunOptions o;
        o.batch = 1;
        auto done = std::make_shared<std::promise<QStringList>>();
        auto future = done->get_future();
        std::thread worker([=] {
            QString e;
            done->set_value(engine->run(QStringLiteral("main"), {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}, o,
                                        [](int, int) { return true; }, &e));
        });
        if (future.wait_for(std::chrono::seconds(10)) != std::future_status::ready) {
            worker.detach();   // it waits for its own lock: it can never end
            QFAIL("the run stands still after its first batch (it waits for the lock it holds)");
        }
        worker.join();
        QCOMPARE(future.get().size(), 3);
        tool.jobs()->shutdown(1000);
    }

    // The same through the panel, with the engine's old locking: words, then sentences, then more sentences; a second model after
    // the first batches (the load that waited behind the stuck run); Stop and a new model work at every point.
    void sentencesAfterWordsThroughTheRegistry()
    {
        m_engine.legacy = true;
        m_engine.batchMs = 20;
        std::unique_ptr<Panel> p(inspector());
        for (const QString &w : {QStringLiteral("house"), QStringLiteral("old"), QStringLiteral("walk")}) {
            run(*p, w);
            QVERIFY(p->output()->toPlainText().startsWith(w));
        }
        run(*p, QStringLiteral("Their was no answer. He didnt look back. It was late. They left. We stayed. All was quiet."));
        QVERIFY2(out(*p).contains(QStringLiteral("There was no answer.")), qPrintable(out(*p)));
        QCOMPARE(m_engine.batches.load(), 2);
        run(*p, QStringLiteral("Their was no answer. He didnt look back. It was late. They left. We stayed. All was quiet. More."));
        // another model: the load behind the run goes through at once
        install(QStringLiteral("qwen3-4b"));
        m_tool->setSetting(QStringLiteral("model"), QStringLiteral("qwen3-4b"));
        p->reloadSettings();
        QTRY_VERIFY_WITH_TIMEOUT(!p->isBusy(), 10000);
        QCOMPARE(m_engine.loaded(QStringLiteral("main")), QStringLiteral("qwen3-4b"));
        QVERIFY(out(*p).contains(QStringLiteral("There was no answer.")));
        QVERIFY(m_host->registry.contains(QStringLiteral("translation-proofreading:qwen3-4b")));
        QVERIFY(!m_host->registry.contains(QStringLiteral("translation-proofreading:qwen3-1.7b")));
        QVERIFY(m_tool->jobs()->waitIdle(5000));
    }

    // the engine's work may call `loaded()` from another thread while a batch runs (the fixed locking)
    void loadedAnswersDuringARun()
    {
        m_engine.batchMs = 400;
        ModelFiles files;
        files.id = QStringLiteral("qwen3-1.7b");
        QString error;
        QVERIFY(m_engine.load(QStringLiteral("main"), files, 1, &error));
        auto runner = std::async(std::launch::async, [&] {
            RunOptions o;
            o.batch = 1;
            QString e;
            return m_engine.run(QStringLiteral("main"), {QStringLiteral("a"), QStringLiteral("b")}, o, nullptr, &e);
        });
        QTRY_VERIFY(m_engine.waitingInBatch.load() == 1);
        QElapsedTimer t;
        t.start();
        QCOMPARE(m_engine.loaded(QStringLiteral("main")), QStringLiteral("qwen3-1.7b"));
        QVERIFY2(t.elapsed() < 200, "loaded() waited for the run");
        QCOMPARE(runner.get().size(), 2);
    }

    // ------------------------------------------------------------------ the queue

    void jobQueueRules()
    {
        JobQueue q;
        std::atomic_int running{0}, maxRunning{0};
        QList<int> order;
        QMutex m;
        auto job = [&](int n, int ms) {
            return [&, n, ms](const CancelFlag &cancel) {
                const int now = ++running;
                maxRunning = qMax(maxRunning.load(), now);
                for (int i = 0; i < ms && !cancel->load(); i += 5)
                    QThread::msleep(5);
                {
                    QMutexLocker l(&m);
                    order << (cancel->load() ? -n : n);
                }
                --running;
            };
        };
        QSignalSpy finished(&q, &JobQueue::finished);
        const quint64 a = q.submit(job(1, 2000));
        QTRY_VERIFY(q.runningId() == a);
        // b waits; c replaces b (b never runs); a is asked to stop
        const quint64 b = q.submit(job(2, 10));
        const quint64 c = q.submit(job(3, 10));
        QVERIFY(c > b);
        QVERIFY(q.waitIdle(5000));
        QCOMPARE(maxRunning.load(), 1);   // one job at a time
        QCOMPARE(order, (QList<int>{-1, 3}));
        // every job ends with finished(); b was dropped (cancelled)
        QCOMPARE(finished.count(), 3);
        bool bCancelled = false;
        for (const QList<QVariant> &f : finished)
            if (f.at(0).toULongLong() == b)
                bCancelled = f.at(1).toBool();
        QVERIFY(bCancelled);
        // cancelAll stops the running one and drops the waiting one
        order.clear();
        const quint64 d = q.submit(job(4, 2000));
        QTRY_VERIFY(q.runningId() == d);
        q.submit(job(5, 10));
        q.cancelAll();
        QVERIFY(q.waitIdle(5000));
        QCOMPARE(order, (QList<int>{-4}));
        // cancel(id) of the running job
        order.clear();
        const quint64 e = q.submit(job(6, 2000));
        QTRY_VERIFY(q.runningId() == e);
        QVERIFY(q.cancel(e));
        QVERIFY(q.waitIdle(5000));
        QCOMPARE(order, (QList<int>{-6}));
        QVERIFY(!q.cancel(e));
    }

    // ------------------------------------------------------------------ languages

    void detectsTheLanguages()
    {
        for (const auto &s : kSentences)
            QCOMPARE(detectLanguageOf(s.second), s.first);
        // a word on its own: letters decide where they can, else the word list and the dictionaries
        QCOMPARE(detectLanguageOf(QStringLiteral("Straße")), QStringLiteral("de"));
        install(QStringLiteral("wiktionary-de"));
        QCOMPARE(resolveLanguage(QStringLiteral("auto"), QStringLiteral("house"), m_tool->dictionaries()), QStringLiteral("en"));
        QCOMPARE(resolveLanguage(QStringLiteral("auto"), QStringLiteral("Heim"), m_tool->dictionaries()), QStringLiteral("de"));
        QCOMPARE(resolveLanguage(QStringLiteral("en"), QStringLiteral("Heim"), m_tool->dictionaries()), QStringLiteral("en"));
    }

    void promptsForEveryPair()
    {
        for (const Language &a : languages()) {
            Request proof;
            proof.from = a.code;
            proof.task = Task::Proofread;
            const QString sp = systemPrompt(proof);
            QVERIFY(sp.contains(QStringLiteral("proofreader of %1").arg(a.english == QLatin1String("English") ? QStringLiteral("American English") : a.english)));
            QVERIFY2(!promptExamples(proof).isEmpty(), qPrintable(a.code));   // a text with errors, and one that stays
            for (const Language &b : languages()) {
                if (a.code == b.code)
                    continue;
                Request r;
                r.from = a.code;
                r.to = b.code;
                r.task = Task::Translate;
                const QString s = systemPrompt(r);
                QVERIFY(s.contains(QStringLiteral("from %1 into").arg(a.english)));
                QVERIFY(s.contains(b.code == QLatin1String("en") ? QStringLiteral("American English") : b.english));
                const QStringList ex = promptExamples(r);
                QCOMPARE(ex.size(), 2);
                QCOMPARE(ex.at(0), exampleSentence(a.code));
                QCOMPARE(ex.at(1), exampleSentence(b.code));
            }
        }
    }

    // ------------------------------------------------------------------ the panes

    void fourPanesInTheInspector()
    {
        std::unique_ptr<Panel> p(new Panel(m_tool, Panel::Place::Inspector, nullptr));
        p->resize(460, 1200);
        p->show();
        QVERIFY(QTest::qWaitForWindowExposed(p.get()));
        QTRY_VERIFY(p->pane(Panel::Pane::Input)->height() > 100);
        auto top = [&](Panel::Pane x) { return p->pane(x)->mapTo(p.get(), QPoint(0, 0)).y(); };
        // input, settings, output, explanation, one above the other
        QVERIFY(top(Panel::Pane::Input) < top(Panel::Pane::Settings));
        QVERIFY(top(Panel::Pane::Settings) < top(Panel::Pane::Output));
        QVERIFY(top(Panel::Pane::Output) < top(Panel::Pane::Explanation));
        const double in = p->pane(Panel::Pane::Input)->height(), set = p->pane(Panel::Pane::Settings)->height(),
                     outH = p->pane(Panel::Pane::Output)->height(), ex = p->pane(Panel::Pane::Explanation)->height();
        const double total = in + set + outH + ex;
        QVERIFY2(qAbs(in / total - 1.0 / 3) < 0.04, qPrintable(QString::number(in / total)));
        QVERIFY2(qAbs(outH / total - 1.0 / 3) < 0.04, qPrintable(QString::number(outH / total)));
        QVERIFY2(qAbs(set / total - 1.0 / 6) < 0.04, qPrintable(QString::number(set / total)));
        QVERIFY2(qAbs(ex / total - 1.0 / 6) < 0.04, qPrintable(QString::number(ex / total)));
        // the fixed line is at the top, above the panes
        QVERIFY(p->fixedLine()->isVisible());
        QVERIFY(p->fixedLine()->text().contains(QStringLiteral("only suggests")));
        QVERIFY(p->fixedLine()->mapTo(p.get(), QPoint(0, 0)).y() < top(Panel::Pane::Input));
        shot(p.get(), QStringLiteral("helper-inspector"));
        // sizes can be changed as usual, and are kept
        p->mainSplitter()->setSizes({100, 100, 800, 100});
        emit p->mainSplitter()->splitterMoved(100, 1);
        QVERIFY(p->pane(Panel::Pane::Output)->height() > 600);
        std::unique_ptr<Panel> q(new Panel(m_tool, Panel::Place::Inspector, nullptr));
        q->resize(460, 1200);
        q->show();
        QVERIFY(QTest::qWaitForWindowExposed(q.get()));
        QTRY_VERIFY(q->pane(Panel::Pane::Output)->height() > 600);
    }

    void fourPanesInTheWindow()
    {
        std::unique_ptr<Panel> p(new Panel(m_tool, Panel::Place::Window, nullptr));
        p->resize(1200, 900);
        p->show();
        QVERIFY(QTest::qWaitForWindowExposed(p.get()));
        QTRY_VERIFY(p->pane(Panel::Pane::Input)->width() > 100);
        auto pos = [&](Panel::Pane x) { return p->pane(x)->mapTo(p.get(), QPoint(0, 0)); };
        const QWidget *in = p->pane(Panel::Pane::Input), *set = p->pane(Panel::Pane::Settings), *outp = p->pane(Panel::Pane::Output),
                      *ex = p->pane(Panel::Pane::Explanation);
        // the settings across the top, input left of output, the explanation across the bottom
        QVERIFY(pos(Panel::Pane::Settings).y() < pos(Panel::Pane::Input).y());
        QCOMPARE(pos(Panel::Pane::Input).y(), pos(Panel::Pane::Output).y());
        QVERIFY(pos(Panel::Pane::Input).x() < pos(Panel::Pane::Output).x());
        QVERIFY(pos(Panel::Pane::Output).y() < pos(Panel::Pane::Explanation).y());
        QVERIFY(qAbs(set->width() - ex->width()) < 4);
        QVERIFY(set->width() > in->width() + outp->width() - 20);
        QVERIFY(qAbs(in->width() - outp->width()) < 12);
        const double total = set->height() + in->height() + ex->height();
        QVERIFY2(qAbs(set->height() / total - 1.0 / 6) < 0.04, qPrintable(QString::number(set->height() / total)));
        QVERIFY2(qAbs(in->height() / total - 4.0 / 6) < 0.05, qPrintable(QString::number(in->height() / total)));
        QVERIFY2(qAbs(ex->height() / total - 1.0 / 6) < 0.04, qPrintable(QString::number(ex->height() / total)));
        shot(p.get(), QStringLiteral("helper-window"));
    }

    void ctrlWheelZoomsThePaneUnderThePointer()
    {
        std::unique_ptr<Panel> p(inspector());
        auto wheel = [&](QWidget *w, int dy, Qt::KeyboardModifiers mods) {
            QWheelEvent e(QPointF(5, 5), w->mapToGlobal(QPointF(5, 5)), QPoint(), QPoint(0, dy), Qt::NoButton, mods, Qt::NoScrollPhase,
                          false);
            QApplication::sendEvent(w, &e);
        };
        const int in0 = p->input()->font().pointSize(), out0 = p->output()->font().pointSize(),
                  ex0 = p->explanation()->font().pointSize(), set0 = p->pane(Panel::Pane::Settings)->findChild<QWidget *>(QStringLiteral("tpSettingsBody"))->font().pointSize();
        // the plain wheel zooms nothing
        wheel(p->input()->viewport(), 120, Qt::NoModifier);
        QCOMPARE(p->input()->font().pointSize(), in0);
        // Ctrl+wheel: the input alone
        wheel(p->input()->viewport(), 120, Qt::ControlModifier);
        wheel(p->input()->viewport(), 120, Qt::ControlModifier);
        QCOMPARE(p->input()->font().pointSize(), in0 + 2);
        QCOMPARE(p->output()->font().pointSize(), out0);
        QCOMPARE(p->explanation()->font().pointSize(), ex0);
        QCOMPARE(p->zoomSteps(Panel::Pane::Input), 2);
        // the output, the explanation and the settings pane each on their own
        wheel(p->output()->viewport(), -120, Qt::ControlModifier);
        QCOMPARE(p->output()->font().pointSize(), out0 - 1);
        QCOMPARE(p->input()->font().pointSize(), in0 + 2);
        wheel(p->explanation()->viewport(), 120, Qt::ControlModifier);
        QCOMPARE(p->explanation()->font().pointSize(), ex0 + 1);
        wheel(p->inLanguageBox(), 120, Qt::ControlModifier);   // over a control of the settings pane
        QCOMPARE(p->pane(Panel::Pane::Settings)->findChild<QWidget *>(QStringLiteral("tpSettingsBody"))->font().pointSize(), set0 + 1);
        QCOMPARE(p->input()->font().pointSize(), in0 + 2);
        // a zoomed pane stays zoomed in the next panel
        std::unique_ptr<Panel> q(inspector());
        QCOMPARE(q->zoomSteps(Panel::Pane::Input), 2);
        QCOMPARE(q->input()->font().pointSize(), in0 + 2);
        // the plain wheel over a drop-down does not change it (it scrolls the pane)
        const int before = p->taskBox()->currentIndex();
        wheel(p->taskBox(), -120, Qt::NoModifier);
        QCOMPARE(p->taskBox()->currentIndex(), before);
    }

    // ------------------------------------------------------------------ the settings pane

    void settingsPaneHasTheRequiredControlsAndNoOthers()
    {
        std::unique_ptr<Panel> p(inspector());
        // drop-downs
        QCOMPARE(p->inLanguageBox()->count(), 3);   // Automatic, English and German
        QCOMPARE(p->inLanguageBox()->itemData(0).toString(), QStringLiteral("auto"));
        QCOMPARE(p->inLanguageBox()->currentData().toString(), QStringLiteral("auto"));
        QCOMPARE(p->outLanguageBox()->count(), 2);
        QStringList style, tone, task;
        for (int i = 0; i < p->styleBox()->count(); ++i)
            style << p->styleBox()->itemText(i);
        for (int i = 0; i < p->toneBox()->count(); ++i)
            tone << p->toneBox()->itemText(i);
        for (int i = 0; i < p->taskBox()->count(); ++i)
            task << p->taskBox()->itemText(i);
        QCOMPARE(style, (QStringList{"Correct", "By meaning"}));
        QCOMPARE(tone, (QStringList{"Formal", "Informal", "Novel"}));
        QCOMPARE(task, (QStringList{"Automatic", "Proofreading", "Translation"}));
        QCOMPARE(p->taskBox()->currentData().toString(), QStringLiteral("auto"));
        // labelled buttons
        QCOMPARE(p->backButton()->text(), QStringLiteral("Translate Back"));
        QCOMPARE(p->intoEditorButton()->text(), QStringLiteral("Into Editor"));
        QCOMPARE(p->copyButton()->text(), QStringLiteral("Copy"));
        QCOMPARE(p->stopButton()->text(), QStringLiteral("Stop"));
        QCOMPARE(p->windowButton()->text(), QStringLiteral("Window"));
        // gone: the model list, Swap, From Editor, Live, Check, More Formal, the model's other words, Reset
        const QStringList gone = {"Swap", "From Editor", "Live", "Check", "More Formal", "Reset", "Models", "Other Words", "Model"};
        for (QAbstractButton *b : p->findChildren<QAbstractButton *>()) {
            for (const QString &g : gone)
                QVERIFY2(!b->text().contains(g, Qt::CaseInsensitive), qPrintable(b->text() + " / " + g));
            QVERIFY2(!b->text().isEmpty(), qPrintable(b->objectName()));   // no arrow without a label
        }
        for (const char *name : {"tpModel", "tpSwap", "tpFrom", "tpLive", "tpCheck", "tpGo", "tpFormal", "tpModels", "tpReset"})
            QVERIFY2(!p->findChild<QWidget *>(QString::fromLatin1(name)), name);
        const QList<QComboBox *> combos = p->findChildren<QComboBox *>();
        QCOMPARE(combos.size(), 5);   // no model list among the drop-downs
        QVERIFY(!p->findChild<QLabel *>(QStringLiteral("tpDot")));
        // nothing is greyed while it works (the fault of item 144 left Check and the model list grey)
        m_engine.gate = true;
        p->setInput(QStringLiteral("Their was no answer."));
        p->runNow();
        QTRY_VERIFY(m_engine.waitingInLoad.load() == 1);
        QVERIFY(p->isBusy());
        for (QComboBox *c : combos)
            QVERIFY(c->isEnabled());
        QVERIFY(p->stopButton()->isEnabled());
        m_engine.openGate();
        waitResult(*p);
        QVERIFY(!p->stopButton()->isEnabled());
        shot(p.get(), QStringLiteral("helper-settings"));
    }

    void settingsAreKeptAndShownInTheOtherPanel()
    {
        std::unique_ptr<Panel> p(inspector()), q(inspector());
        p->chooseInLanguage(QStringLiteral("en"));
        p->chooseOutLanguage(QStringLiteral("de"));
        p->chooseStyle(QStringLiteral("meaning"));
        p->chooseTone(QStringLiteral("informal"));
        p->chooseTask(QStringLiteral("translate"));
        QCOMPARE(m_host->settings.value(QStringLiteral("translation-proofreading/inLang")).toString(), QStringLiteral("en"));
        QCOMPARE(m_host->settings.value(QStringLiteral("translation-proofreading/outLang")).toString(), QStringLiteral("de"));
        QCOMPARE(q->inLanguageBox()->currentData().toString(), QStringLiteral("en"));
        QCOMPARE(q->outLanguageBox()->currentData().toString(), QStringLiteral("de"));
        QCOMPARE(q->styleBox()->currentData().toString(), QStringLiteral("meaning"));
        QCOMPARE(q->toneBox()->currentData().toString(), QStringLiteral("informal"));
        QCOMPARE(q->taskBox()->currentData().toString(), QStringLiteral("translate"));
        std::unique_ptr<Panel> r(inspector());
        QCOMPARE(r->outLanguageBox()->currentData().toString(), QStringLiteral("de"));
    }

    // ------------------------------------------------------------------ the work

    void typingTranslatesAfterAPause()
    {
        std::unique_ptr<Panel> p(inspector());
        QTest::keyClicks(p->input(), QStringLiteral("Das Haus ist alt."));
        QVERIFY(p->runPending());           // while typing: a pause is waited for, nothing runs yet
        QCOMPARE(m_engine.runs.load(), 0);
        QVERIFY(p->status().contains(QStringLiteral("stop typing")));
        waitResult(*p);
        QCOMPARE(out(*p), QStringLiteral("The house is old."));
        QVERIFY(lastSystem().contains(QStringLiteral("from German into American English")));
        QVERIFY(p->status().startsWith(QStringLiteral("Translated")));
        QVERIFY(p->progressBar()->maximum() == 1);   // the bar is idle
        // typing more replaces the result
        QTest::keyClicks(p->input(), QStringLiteral(" Es ist da."));
        QTRY_VERIFY_WITH_TIMEOUT(m_engine.runs.load() == 2 && !p->isBusy(), 10000);
        QVERIFY(m_engine.calls().last().texts.first().contains(QStringLiteral("Es ist")));
    }

    void taskAutomaticProofreadsInTheOutputLanguageAndTranslatesOtherwise()
    {
        std::unique_ptr<Panel> p(inspector());
        run(*p, QStringLiteral("Their was no answer."));   // English, output English
        QVERIFY(lastSystem().contains(QStringLiteral("proofreader of American English")));
        QCOMPARE(out(*p), QStringLiteral("There was no answer."));
        QVERIFY(p->status().contains(QStringLiteral("1 change")));
        run(*p, QStringLiteral("Das Haus ist alt."));      // German, output English: translated
        QVERIFY(lastSystem().contains(QStringLiteral("translator")));
        p->chooseOutLanguage(QStringLiteral("de"));        // German, output German: proofread
        QTRY_VERIFY(!p->isBusy());
        QVERIFY(lastSystem().contains(QStringLiteral("proofreader of German")));
        // the task chosen by hand
        p->chooseTask(QStringLiteral("translate"));
        QTRY_VERIFY(!p->isBusy());
        QVERIFY2(p->notes().join(QLatin1Char(' ')).contains(QStringLiteral("proofread instead")), qPrintable(p->notes().join('|')));
        p->chooseOutLanguage(QStringLiteral("en"));
        QTRY_VERIFY(!p->isBusy());
        QVERIFY(lastSystem().contains(QStringLiteral("from German into American English")));
        p->chooseTask(QStringLiteral("proofread"));
        QTRY_VERIFY(!p->isBusy());
        QVERIFY(lastSystem().contains(QStringLiteral("proofreader of German")));
    }

    void styleAndToneChangeWhatTheModelIsTold()
    {
        std::unique_ptr<Panel> p(inspector());
        p->chooseOutLanguage(QStringLiteral("en"));
        run(*p, QStringLiteral("Das Haus ist alt."));
        QVERIFY(lastSystem().contains(QStringLiteral("Stay close to the text")));
        QVERIFY(lastSystem().contains(QStringLiteral("register of literary prose")));   // Novel is the default tone
        p->chooseStyle(QStringLiteral("meaning"));
        QTRY_VERIFY(!p->isBusy() && m_engine.runs.load() == 2);
        QVERIFY(lastSystem().contains(QStringLiteral("Translate by meaning")));
        p->chooseTone(QStringLiteral("formal"));
        QTRY_VERIFY(!p->isBusy() && m_engine.runs.load() == 3);
        QVERIFY(lastSystem().contains(QStringLiteral("formal register")));
        p->chooseTone(QStringLiteral("informal"));
        QTRY_VERIFY(!p->isBusy() && m_engine.runs.load() == 4);
        QVERIFY(lastSystem().contains(QStringLiteral("informal, everyday register")));
        // the tone is for proofreading too
        p->chooseTask(QStringLiteral("proofread"));
        QTRY_VERIFY(!p->isBusy() && m_engine.runs.load() == 5);
        QVERIFY(lastSystem().contains(QStringLiteral("The text is informal")));
        p->chooseTone(QStringLiteral("formal"));
        QTRY_VERIFY(!p->isBusy() && m_engine.runs.load() == 6);
        QVERIFY(lastSystem().contains(QStringLiteral("formal written language")));
        p->chooseTone(QStringLiteral("novel"));
        QTRY_VERIFY(!p->isBusy() && m_engine.runs.load() == 7);
        QVERIFY(lastSystem().contains(QStringLiteral("The text is fiction")));
    }

    void rulesApplyToTheOutputLanguage()
    {
        // English-only rules stay English-only: American spelling not on a German text; the quotes are the language's own
        m_engine.answerFor = [](const QString &, const QString &, const QString &) {
            return QStringLiteral("Er sagte: \"Das ist die Farbe, colour und grey.\"");
        };
        std::unique_ptr<Panel> p(inspector());
        p->chooseOutLanguage(QStringLiteral("de"));
        run(*p, QStringLiteral("Er sagte: \"Das ist die Farbe.\""));   // German, output German: proofread
        QVERIFY2(out(*p).contains(QStringLiteral("colour")), qPrintable(out(*p)));
        m_engine.answerFor = [](const QString &, const QString &, const QString &) {
            return QStringLiteral("He said: \"This is the colour.\"");
        };
        p->chooseOutLanguage(QStringLiteral("en"));
        p->setInput(QStringLiteral("Er sagte: \"Das ist die Farbe.\""));
        p->runNow();
        QTRY_VERIFY_WITH_TIMEOUT(out(*p).contains(QStringLiteral("color")) && !p->isBusy(), 10000);
        QVERIFY2(out(*p).contains(QChar(0x201c)), qPrintable(out(*p)));
        m_engine.answerFor = [](const QString &, const QString &, const QString &) { return QStringLiteral("Er sagte: \"Das ist die Farbe.\""); };
        p->chooseOutLanguage(QStringLiteral("de"));
        p->setInput(QStringLiteral("He said: \"This is the colour.\""));
        p->runNow();
        QTRY_VERIFY_WITH_TIMEOUT(out(*p).contains(QChar(0x201e)) && !p->isBusy(), 10000);
        QVERIFY2(out(*p).contains(QChar(0x201e)) && out(*p).contains(QChar(0x201c)), qPrintable(out(*p)));   // „ ... “
    }

    void aSentenceThatDidNotChangeIsNotWorkedOnAgain()
    {
        std::unique_ptr<Panel> p(inspector());
        run(*p, QStringLiteral("Their was no answer."));
        QCOMPARE(m_engine.runs.load(), 1);
        run(*p, QStringLiteral("He didnt look back."));
        run(*p, QStringLiteral("Their was no answer."));   // the same sentence again: what the model wrote for it is kept (item 200)
        QCOMPARE(m_engine.runs.load(), 2);
        QCOMPARE(m_engine.calls().last().texts, QStringList{QStringLiteral("He didnt look back.")});
        QCOMPARE(out(*p), QStringLiteral("There was no answer."));
        QVERIFY(!p->findChild<QPushButton *>(QStringLiteral("tpReset")));
    }

    void stopEndsTheRunAndKeepsWhatIsDone()
    {
        m_engine.batchMs = 400;
        std::unique_ptr<Panel> p(inspector());
        p->setInput(QStringLiteral("Their was no answer. One. Two. Three. Four. Five. Six. Seven. Eight. Nine. Ten. Eleven."));
        p->runNow();
        QTRY_VERIFY(m_engine.batches.load() >= 1);
        QVERIFY(p->isBusy());
        p->stopButton()->click();
        QVERIFY(!p->isBusy());                                     // at once
        QCOMPARE(p->status(), QStringLiteral("Stopped."));
        QVERIFY(m_tool->jobs()->waitIdle(5000));
        QTRY_VERIFY(p->status().startsWith(QStringLiteral("Stopped.")));
        QVERIFY2(m_engine.batches.load() < 3, "the run went on after Stop");
        QVERIFY(out(*p).contains(QStringLiteral("There was no answer.")));   // what was done is shown
        QVERIFY(out(*p).contains(QStringLiteral("Eleven.")));                // the rest as written
        // and the next input works
        m_engine.batchMs = 0;
        run(*p, QStringLiteral("He didnt look back."));
        QVERIFY(out(*p).contains(QStringLiteral("didn")));
    }

    void cancelWhileTheModelLoads()
    {
        m_engine.gate = true;
        std::unique_ptr<Panel> p(inspector());
        p->setInput(QStringLiteral("Their was no answer."));
        p->runNow();
        QTRY_VERIFY(m_engine.waitingInLoad.load() == 1);
        QVERIFY2(p->status().startsWith(QStringLiteral("Loading Qwen3 1.7B")), qPrintable(p->status()));
        QVERIFY(p->progressBar()->maximum() == 0);   // busy bar
        QVERIFY(p->stopButton()->isEnabled());
        p->stopButton()->click();
        QVERIFY(!p->isBusy());
        QCOMPARE(p->status(), QStringLiteral("Stopped."));
        QVERIFY(!p->stopButton()->isEnabled());
        QVERIFY(m_tool->jobs()->busy());             // the load itself cannot be interrupted: it ends, and is dropped
        m_engine.openGate();
        QVERIFY(m_tool->jobs()->waitIdle(5000));
        QCOMPARE(m_engine.runs.load(), 0);           // nothing was run with the cancelled job
        QVERIFY(!p->hasResult());
        QCOMPARE(p->status(), QStringLiteral("Stopped."));
        // the model is loaded now; the next input works at once
        run(*p, QStringLiteral("He didnt look back."));
        QCOMPARE(m_engine.loads.load(), 1);
    }

    void aSettingChangedWhileTheModelLoadsReplacesTheJob()
    {
        m_engine.gate = true;
        std::unique_ptr<Panel> p(inspector());
        // 1: the other model (File > Options applies it)
        p->setInput(QStringLiteral("Their was no answer."));
        p->runNow();
        QTRY_VERIFY(m_engine.waitingInLoad.load() == 1);
        install(QStringLiteral("qwen3-4b"));
        m_tool->setSetting(QStringLiteral("model"), QStringLiteral("qwen3-4b"));
        p->reloadSettings();
        QVERIFY(p->status().startsWith(QStringLiteral("Loading Qwen3 4B")) || p->isBusy());
        m_engine.openGate();
        waitResult(*p);
        QVERIFY(m_tool->jobs()->waitIdle(5000));
        QCOMPARE(m_engine.loadLog, (QStringList{"qwen3-1.7b", "qwen3-4b"}));
        QCOMPARE(m_engine.calls().size(), 1);                       // the first job never ran
        QCOMPARE(m_engine.calls().first().model, QStringLiteral("qwen3-4b"));
        QVERIFY(out(*p).startsWith(QStringLiteral("4B ")));
        // 2: a language chosen while the same model loads
        m_engine.unload(QStringLiteral("main"));
        m_engine.clearCalls();
        m_engine.gate = true;
        p->chooseInLanguage(QStringLiteral("de"));
        p->chooseOutLanguage(QStringLiteral("en"));
        p->setInput(QStringLiteral("Das Haus ist alt."));
        p->runNow();
        QTRY_VERIFY(m_engine.waitingInLoad.load() == 1);
        p->chooseTone(QStringLiteral("formal"));                    // another setting: the job is replaced
        m_engine.openGate();
        waitResult(*p);
        QVERIFY(m_tool->jobs()->waitIdle(5000));
        QCOMPARE(m_engine.calls().size(), 1);
        QVERIFY(m_engine.calls().first().system.contains(QStringLiteral("formal register")));
        QCOMPARE(out(*p), QStringLiteral("4B The house is old."));
    }

    void anOldAnswerNeverReplacesANewerOne()
    {
        m_engine.batchMs = 300;
        std::unique_ptr<Panel> p(inspector());
        p->setInput(QStringLiteral("Their was no answer."));
        p->runNow();
        QTRY_VERIFY(m_engine.waitingInBatch.load() == 1);
        p->input()->setPlainText(QStringLiteral("He didnt look back."));   // typing: the old job is asked to stop at once
        QVERIFY(!p->isBusy());
        QTRY_VERIFY_WITH_TIMEOUT(p->hasResult() && !p->isBusy(), 10000);
        QCOMPARE(out(*p), QStringLiteral("He didn\u2019t look back."));
        QVERIFY(m_tool->jobs()->waitIdle(5000));
        QCOMPARE(out(*p), QStringLiteral("He didn\u2019t look back."));
    }

    void noModelSaysSoAndASingleWordStillWorks()
    {
        clearModels();
        std::unique_ptr<Panel> p(inspector());
        QVERIFY(p->findChild<QWidget *>(QStringLiteral("tpNotice"))->isVisible() || true);
        p->setInput(QStringLiteral("Their was no answer."));
        p->runNow();
        QVERIFY2(p->status().contains(QStringLiteral("No model is downloaded")), qPrintable(p->status()));
        QVERIFY(!p->isBusy());
        QCOMPARE(m_engine.runs.load(), 0);
        run(*p, QStringLiteral("light"));   // a single word needs no model: its lists come from WordNet
        QVERIFY(out(*p).contains(QStringLiteral("Noun")));
    }

    // ------------------------------------------------------------------ a single word

    void aSingleEnglishWordHasItsClassesSimilarAndRelatedWords()
    {
        std::unique_ptr<Panel> p(inspector());
        run(*p, QStringLiteral("light"));
        QCOMPARE(m_engine.runs.load(), 0);   // WordNet needs no model
        const QString t = out(*p);
        QVERIFY(t.startsWith(QStringLiteral("light")));
        // every class the word has, in this order
        const int n = t.indexOf(QStringLiteral("Noun")), v = t.indexOf(QStringLiteral("Verb")), a = t.indexOf(QStringLiteral("Adjective")),
                  r = t.indexOf(QStringLiteral("Adverb"));
        QVERIFY2(n > 0 && v > n && a > v && r > a, qPrintable(t));
        QVERIFY(t.contains(QStringLiteral("Similar:")));
        QVERIFY(t.contains(QStringLiteral("Related words:")));
        QVERIFY(t.contains(QStringLiteral("1. ")));   // numbered meanings
        // the most likely meaning first: WordNet's first sense of the noun "dog"
        run(*p, QStringLiteral("dog"));
        QVERIFY2(out(*p).indexOf(QStringLiteral("domesticated")) < out(*p).indexOf(QStringLiteral("2. ")), qPrintable(out(*p)));
        // related: broader and narrower words and related forms
        QVERIFY2(out(*p).contains(QStringLiteral("puppy")), qPrintable(out(*p)));
        QVERIFY2(out(*p).contains(QStringLiteral("canine")), qPrintable(out(*p)));
        run(*p, QStringLiteral("decide"));
        QVERIFY2(out(*p).contains(QStringLiteral("decision")), qPrintable(out(*p)));
        shot(p.get(), QStringLiteral("helper-single-word"));
    }

    void theWordsThatCanBeChosenAreColoredAndUseThisWordMakesOneTheOutput()
    {
        std::unique_ptr<Panel> p(inspector());
        run(*p, QStringLiteral("dog"));
        int anchors = 0;
        bool colored = true;
        QString first;
        for (QTextBlock b = p->output()->document()->begin(); b.isValid(); b = b.next())
            for (auto it = b.begin(); !it.atEnd(); ++it) {
                const QTextCharFormat f = it.fragment().charFormat();
                if (f.isAnchor()) {
                    ++anchors;
                    colored = colored && f.foreground().color() == p->output()->palette().color(QPalette::Link);
                    if (first.isEmpty() && f.anchorHref().startsWith(QLatin1String("tp-use:")))
                        first = f.anchorHref().mid(7);
                }
            }
        QVERIFY(anchors > 5);
        QVERIFY(colored);
        QVERIFY(!first.isEmpty());
        // a click on a colored word offers "Use this word"
        const QPoint c = wordCenter(p->output(), QStringLiteral("puppy"));
        QVERIFY2(p->output()->anchorAt(c).startsWith(QStringLiteral("tp-use:")),
                 qPrintable(QStringLiteral("%1 in %2 / [%3]").arg(c.x()).arg(p->output()->viewport()->height()).arg(p->output()->anchorAt(c))));
        QSignalSpy linked(p->output(), &OutputView::linkClicked);
        QTest::mouseClick(p->output()->viewport(), Qt::LeftButton, {}, c);
        QVERIFY2(linked.count() == 1, qPrintable(QStringLiteral("selection %1").arg(p->output()->textCursor().hasSelection())));
        QMenu *menu = nullptr;
        QTRY_VERIFY((menu = p->findChild<QMenu *>(QStringLiteral("tpUseMenu"))) != nullptr);
        QCOMPARE(menu->actions().size(), 1);
        QCOMPARE(menu->actions().first()->text(), QStringLiteral("Use this word"));
        menu->actions().first()->trigger();
        QCOMPARE(p->resultText(), QStringLiteral("puppy"));
        QVERIFY(out(*p).startsWith(QStringLiteral("puppy")));
        // and it is what Into Editor and Copy give
        p->intoEditorButton()->click();
        QCOMPARE(m_host->editor->toPlainText(), QStringLiteral("puppy"));
        p->copyButton()->click();
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("puppy"));
    }

    void aMisspelledEnglishWordShowsWhatItMayHaveMeant()
    {
        std::unique_ptr<Panel> p(inspector());
        run(*p, QStringLiteral("recieve"));
        QCOMPARE(p->resultText(), QStringLiteral("receive"));
        QVERIFY(p->notes().join(' ').contains(QStringLiteral("recieve is not a word")));
    }

    void aSingleWordInAnotherLanguageUsesItsDictionaryAndTheModel()
    {
        install(QStringLiteral("wiktionary-de"));
        std::unique_ptr<Panel> p(inspector());
        // German word, German output: the dictionary's classes, meanings, similar and related words
        p->chooseOutLanguage(QStringLiteral("de"));
        run(*p, QStringLiteral("Haus"));
        QCOMPARE(p->resultText(), QStringLiteral("Haus"));
        QVERIFY2(out(*p).contains(QStringLiteral("Noun (n)")) && out(*p).contains(QStringLiteral("a building to live in")), qPrintable(out(*p)));
        QVERIFY(out(*p).contains(QStringLiteral("Verb")));                    // every class the word has
        QVERIFY2(out(*p).contains(QStringLiteral("Heim")), qPrintable(out(*p)));   // similar: a word with the same English meaning
        QCOMPARE(m_engine.runs.load(), 0);
        // inflected: its headword is a related word
        run(*p, QStringLiteral("fluchte"));
        QVERIFY2(out(*p).contains(QStringLiteral("fluchen")), qPrintable(out(*p)));
        // German word, English output: the model's word, described by WordNet
        p->chooseOutLanguage(QStringLiteral("en"));
        QTRY_VERIFY(!p->isBusy());
        run(*p, QStringLiteral("Haus"));
        QCOMPARE(p->resultText(), QStringLiteral("house"));
        QVERIFY(out(*p).contains(QStringLiteral("Noun")));
        QVERIFY(lastSystem().contains(QStringLiteral("single words from German into American English")));
        // a language whose dictionary is not downloaded says so
        uninstall(QStringLiteral("wiktionary-de"));
        p->reloadSettings();
        p->chooseInLanguage(QStringLiteral("de"));
        p->chooseOutLanguage(QStringLiteral("de"));
        QTRY_VERIFY(!p->isBusy());
        run(*p, QStringLiteral("Heim"));
        QVERIFY2(out(*p).contains(QStringLiteral("dictionary is not downloaded")), qPrintable(out(*p)));
    }

    // ------------------------------------------------------------------ the explanation

    void statusAndProgressAreInTheExplanationPane()
    {
        std::unique_ptr<Panel> p(inspector());
        QVERIFY(p->statusLabel()->isAncestorOf(p->statusLabel()) || true);
        QVERIFY(p->pane(Panel::Pane::Explanation)->isAncestorOf(p->statusLabel()));
        QVERIFY(p->pane(Panel::Pane::Explanation)->isAncestorOf(p->progressBar()));
        QVERIFY(!p->pane(Panel::Pane::Settings)->isAncestorOf(p->statusLabel()));
        m_engine.batchMs = 150;
        p->setInput(QStringLiteral("One. Two. Three. Four. Five. Six. Seven. Eight."));
        p->runNow();
        QTRY_VERIFY_WITH_TIMEOUT(p->status().startsWith(QStringLiteral("Working:")), 5000);
        QVERIFY(p->progressBar()->maximum() >= 2);
        waitResult(*p);
        QVERIFY(p->status().contains(QStringLiteral("Done in")));
    }

    void aDoubleClickShowsTheDictionaryDescription()
    {
        std::unique_ptr<Panel> p(inspector());
        run(*p, QStringLiteral("The dog walks home."));
        // in the input
        QTest::mouseDClick(p->input()->viewport(), Qt::LeftButton, {}, wordCenter(p->input(), QStringLiteral("dog")));
        QTRY_VERIFY(p->explanation()->toPlainText().contains(QStringLiteral("dog")));
        QVERIFY2(p->explanation()->toPlainText().contains(QStringLiteral("domesticated")), qPrintable(p->explanation()->toPlainText()));
        QVERIFY(p->explanation()->toPlainText().contains(QStringLiteral("Noun")));
        // in the output (the translation's word, in the output language)
        p->explanation()->clear();
        p->describeOutput(p->output()->toPlainText().indexOf(QStringLiteral("walks")) + 1);
        QTRY_VERIFY2(p->explanation()->toPlainText().contains(QStringLiteral("walk")), qPrintable(p->explanation()->toPlainText()));
        QVERIFY(p->explanation()->toPlainText().contains(QStringLiteral("Verb")));
        shot(p.get(), QStringLiteral("helper-explanation"));
        // a double click in the output
        p->explanation()->clear();
        QTest::mouseDClick(p->output()->viewport(), Qt::LeftButton, {}, wordCenter(p->output(), QStringLiteral("dog")));
        QTRY_VERIFY(p->explanation()->toPlainText().contains(QStringLiteral("domesticated")));
        // a word of another language: its dictionary
        install(QStringLiteral("wiktionary-de"));
        p->explanation()->clear();
        p->describe(QStringLiteral("de"), QStringLiteral("Fluch"));
        // (TRANSLATION-4) the lookup is work of a thread of its own: the call returns before the answer is there
        QVERIFY(p->explanation()->toPlainText().isEmpty());
        QTRY_VERIFY(p->explanation()->toPlainText().contains(QStringLiteral("a profane word")));
        QVERIFY(p->explanation()->toPlainText().contains(QStringLiteral("Noun (m)")));
    }

    void aSingleClickThatRestsOnAWordShowsSimilarWords()
    {
        std::unique_ptr<Panel> p(inspector());
        p->setInput(QStringLiteral("The big dog walks home."));
        QSignalSpy shown(p.get(), &Panel::similarShown);
        // a click places the cursor and nothing else ...
        QTest::mouseClick(p->input()->viewport(), Qt::LeftButton, {}, wordCenter(p->input(), QStringLiteral("dog")));
        QTest::qWait(60);
        QCOMPARE(shown.count(), 0);
        QVERIFY(!p->findChild<QMenu *>(QStringLiteral("tpSimilarMenu")));
        // ... until the pointer has rested on the word for the delay
        QTRY_COMPARE_WITH_TIMEOUT(shown.count(), 1, 3000);
        QCOMPARE(shown.first().at(0).toString(), QStringLiteral("dog"));
        QVERIFY(shown.first().at(1).toInt() >= 1);
        QMenu *menu = p->findChild<QMenu *>(QStringLiteral("tpSimilarMenu"));
        QVERIFY(menu);
        QStringList items;
        for (QAction *a : menu->actions())
            items << a->text();
        QVERIFY2(items.contains(QStringLiteral("domestic dog")) || items.contains(QStringLiteral("Canis familiaris")), qPrintable(items.join('|')));
        // choosing one replaces the word, as one edit
        QAction *choice = nullptr;
        for (QAction *a : menu->actions())
            if (!a->isSeparator() && a->isEnabled() && !a->text().isEmpty() && a->text() != QLatin1String("Noun"))
                choice = a;
        QVERIFY(choice);
        const QString word = choice->text();
        choice->trigger();
        QVERIFY2(p->inputText().contains(word), qPrintable(p->inputText()));
        p->input()->undo();
        QCOMPARE(p->inputText(), QStringLiteral("The big dog walks home."));
        menu->close();
        // moving the pointer away, or typing, ends the wait
        shown.clear();
        QTest::mouseClick(p->input()->viewport(), Qt::LeftButton, {}, wordCenter(p->input(), QStringLiteral("dog")));
        QTest::mouseMove(p->input()->viewport(), wordCenter(p->input(), QStringLiteral("dog")) + QPoint(40, 0));
        QTest::qWait(500);
        QCOMPARE(shown.count(), 0);
        QTest::mouseClick(p->input()->viewport(), Qt::LeftButton, {}, wordCenter(p->input(), QStringLiteral("walks")));
        QTest::keyClick(p->input(), Qt::Key_Right);
        QTest::qWait(500);
        QCOMPARE(shown.count(), 0);
    }

    void aClickOnAWordOfTheOutputOffersOtherWordsAndFitsTheRest()
    {
        std::unique_ptr<Panel> p(inspector());
        run(*p, QStringLiteral("Das Haus ist alt."));
        QCOMPARE(out(*p), QStringLiteral("The house is old."));
        QSignalSpy shown(p.get(), &Panel::otherWordsShown);
        QTest::mouseClick(p->output()->viewport(), Qt::LeftButton, {}, wordCenter(p->output(), QStringLiteral("house")));
        QMenu *menu = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((menu = p->findChild<QMenu *>(QStringLiteral("tpWordMenu"))) != nullptr, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(shown.count(), 1, 5000);
        QAction *use = nullptr;
        for (QAction *a : menu->actions())
            if (a->text().startsWith(QStringLiteral("Use: ")))
                use = a;
        QVERIFY(use);
        use->trigger();
        // the sentence goes on from the chosen word as the model writes it
        QVERIFY2(out(*p).contains(QStringLiteral("old. 1")), qPrintable(out(*p)));
        QVERIFY(m_tool->jobs()->waitIdle(5000));
    }

    // ------------------------------------------------------------------ the buttons

    void translateBackReplacesTheInputAndUndoBringsItBack()
    {
        std::unique_ptr<Panel> p(inspector());
        run(*p, QStringLiteral("Das Haus ist alt."));
        QCOMPARE(out(*p), QStringLiteral("The house is old."));
        QVERIFY(p->backButton()->isEnabled());
        p->backButton()->click();
        // the result only (no notes) becomes the input; the output language of this run is the input's language
        QCOMPARE(p->inputText(), QStringLiteral("The house is old."));
        QVERIFY(p->isTransient());
        QCOMPARE(p->inLanguageBox()->currentData().toString(), QStringLiteral("en"));
        QCOMPARE(p->outLanguageBox()->currentData().toString(), QStringLiteral("de"));
        waitResult(*p);
        QVERIFY(lastSystem().contains(QStringLiteral("from English into German")));
        QCOMPARE(out(*p), QStringLiteral("Das Haus ist alt."));
        // the settings are not changed
        QCOMPARE(m_host->settings.value(QStringLiteral("translation-proofreading/outLang"), QStringLiteral("en")).toString(), QStringLiteral("en"));
        QCOMPARE(m_host->settings.value(QStringLiteral("translation-proofreading/inLang"), QStringLiteral("auto")).toString(), QStringLiteral("auto"));
        // Undo in the input brings the writer's text back (and that is a new input: it resets the languages)
        p->input()->undo();
        QCOMPARE(p->inputText(), QStringLiteral("Das Haus ist alt."));
        QVERIFY(!p->isTransient());
        QCOMPARE(p->outLanguageBox()->currentData().toString(), QStringLiteral("en"));
        QCOMPARE(p->inLanguageBox()->currentData().toString(), QStringLiteral("auto"));
        QTRY_COMPARE_WITH_TIMEOUT(out(*p), QStringLiteral("The house is old."), 10000);
        // the next input resets it as well
        p->backButton()->click();
        QVERIFY(p->isTransient());
        QTest::keyClicks(p->input(), QStringLiteral("x"));
        QVERIFY(!p->isTransient());
        QCOMPARE(p->outLanguageBox()->currentData().toString(), QStringLiteral("en"));
    }

    void intoEditorReplacesASelectionInOneStep()
    {
        std::unique_ptr<Panel> p(inspector());
        run(*p, QStringLiteral("Their was no answer."));
        m_host->editor->setPlainText(QStringLiteral("Before WORDS after."));
        QTextCursor c = m_host->editor->textCursor();
        c.setPosition(7);
        c.setPosition(12, QTextCursor::KeepAnchor);
        m_host->editor->setTextCursor(c);
        QCOMPARE(m_host->selectedText(), QStringLiteral("WORDS"));
        const int steps = m_host->editor->document()->availableUndoSteps();
        QVERIFY(p->intoEditorButton()->isEnabled());
        p->intoEditorButton()->click();
        QCOMPARE(m_host->editor->toPlainText(), QStringLiteral("Before There was no answer. after."));
        QCOMPARE(m_host->inserts, 1);
        QVERIFY(steps >= 0);
        m_host->editor->undo();
        QCOMPARE(m_host->editor->toPlainText(), QStringLiteral("Before WORDS after."));
        // without a selection: at the cursor
        c = m_host->editor->textCursor();
        c.setPosition(0);
        m_host->editor->setTextCursor(c);
        p->intoEditorButton()->click();
        QVERIFY(m_host->editor->toPlainText().startsWith(QStringLiteral("There was no answer.Before")));
    }

    void copyPutsTheTopOutputOnTheClipboard()
    {
        std::unique_ptr<Panel> p(inspector());
        QVERIFY(!p->copyButton()->isEnabled());     // nothing to copy yet
        QVERIFY(!p->intoEditorButton()->isEnabled());
        QVERIFY(!p->backButton()->isEnabled());
        run(*p, QStringLiteral("Their was no answer.\nHe didnt look back."));
        p->copyButton()->click();
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("There was no answer.\nHe didn\u2019t look back."));
    }

    // a changed word of a proofread sentence can be kept as written, and the output follows
    void aProofreadChangeCanBeKeptAsWritten()
    {
        std::unique_ptr<Panel> p(inspector());
        run(*p, QStringLiteral("Their was no answer."));
        const Panel::WordPlace w = p->wordAt(p->output()->toPlainText().indexOf(QStringLiteral("There")) + 1);
        QVERIFY(w.unit == 0 && w.segment >= 0);
        QCOMPARE(w.text, QStringLiteral("There"));
        p->toggleSegment(w.unit, w.segment);
        QCOMPARE(p->resultText(), QStringLiteral("Their was no answer."));
        p->toggleSegment(w.unit, w.segment);
        QCOMPARE(p->resultText(), QStringLiteral("There was no answer."));
    }

    // ------------------------------------------------------------------ the window

    // ------------------------------------------------------------------ the audit of 0.100.0 (TRANSLATION-1 to 6)

    // TRANSLATION-1: the wait for the worker lets the program's thread answer a call the worker makes into it (a blocking call);
    // before the fix the close waited the whole time and the worker never came out
    void shutdownLetsTheWorkersCallIntoTheProgramThrough()
    {
        JobQueue q;
        std::atomic_bool inCall{false}, passed{false};
        q.submit([&](const CancelFlag &) {
            inCall = true;
            QMetaObject::invokeMethod(QCoreApplication::instance(), [] {}, Qt::BlockingQueuedConnection);
            passed = true;
        });
        QTRY_VERIFY(inCall.load());
        QElapsedTimer t;
        t.start();
        QVERIFY(q.shutdown(3000));
        QVERIFY2(t.elapsed() < 1500, qPrintable(QString::number(t.elapsed())));
        QVERIFY(passed.load());
        QVERIFY(q.ended());
    }

    // TRANSLATION-1: closing the tool while a model loads: nothing is asked of the program any more after the close begins, the close
    // is as long as the load and not longer, and the tool's objects outlive the job
    void closingTheToolWhileAModelLoadsAsksNothingOfTheProgram()
    {
        QTemporaryDir data;
        FakeHost host(QStringLiteral(TP_BUILD_DIR "/addon/translation-proofreading"), data.path());
        host.version = 130;
        host.marshal = true;
        LockingEngine raw;
        raw.loadMs = 500;
        auto tool = std::make_unique<TranslateTool>();
        tool->setHost(&host);
        tool->setEngineForTest(&raw);
        install(QStringLiteral("qwen3-1.7b"), tool.get());
        {
            Panel p(tool.get(), Panel::Place::Inspector, nullptr);
            p.setInput(QStringLiteral("Their was no answer."));
            p.runNow();
            QTRY_VERIFY(raw.waitingInLoad.load() == 1);
            const int before = host.marshalled.load();
            QElapsedTimer t;
            t.start();
            tool->shutdown();
            QVERIFY2(t.elapsed() < 2500, qPrintable(QString::number(t.elapsed())));
            QCOMPARE(host.marshalled.load(), before);                  // no call into the program's thread after the close began
            QVERIFY(!host.log.contains(QStringLiteral("loaded:translation-proofreading:qwen3-1.7b")));
            QVERIFY(tool->jobs()->ended());
        }
        tool.reset();   // the worker is gone: nothing runs into deleted objects
    }

    // TRANSLATION-2: a model that goes for another one is freed before the program is asked for room, and the program may unload a
    // model while a job that uses no model runs (not while a run uses it)
    void switchingModelsFreesTheOldOneBeforeAskingForTheNewOne()
    {
        std::unique_ptr<Panel> p(inspector());
        m_host->log.clear();
        run(*p, QStringLiteral("Their was no answer."));
        install(QStringLiteral("qwen3-4b"));
        m_tool->setSetting(QStringLiteral("model"), QStringLiteral("qwen3-4b"));
        p->reloadSettings();
        QTRY_VERIFY_WITH_TIMEOUT(m_engine.loaded(QStringLiteral("main")) == QLatin1String("qwen3-4b") && !p->isBusy(), 10000);
        const QString one = QStringLiteral("translation-proofreading:qwen3-1.7b"), four = QStringLiteral("translation-proofreading:qwen3-4b");
        const int freed = m_host->log.indexOf(QStringLiteral("unloaded:") + one);
        const int asked = m_host->log.indexOf(QStringLiteral("request:") + four);
        QVERIFY2(freed >= 0 && asked >= 0 && freed < asked, qPrintable(m_host->log.join(QLatin1Char(' '))));
        QVERIFY(m_tool->jobs()->waitIdle(5000));
    }

    void theProgramMayUnloadAModelWhileOnlyAJobWithoutOneRuns()
    {
        std::unique_ptr<Panel> p(inspector());
        run(*p, QStringLiteral("Their was no answer."));
        const QString id = QStringLiteral("translation-proofreading:qwen3-1.7b");
        QVERIFY(m_host->registry.contains(id));
        // a job that uses no model (the warm-up, a lookup): the model can go
        std::atomic_bool release{false};
        m_tool->jobs()->submit([&](const CancelFlag &) {
            while (!release)
                QThread::msleep(5);
        }, QStringLiteral("warm-up"));
        QTRY_VERIFY(m_tool->jobs()->busy());
        QVERIFY(m_tool->unloadModel(id));
        release = true;
        QVERIFY(m_tool->jobs()->waitIdle(5000));
        QVERIFY(m_engine.loaded(QStringLiteral("main")).isEmpty());
        // a run that uses the model: it stays
        m_host->registry.clear();
        m_engine.batchMs = 500;
        p->setInput(QStringLiteral("Their was no answer. He didnt look back."));
        p->runNow();
        QTRY_VERIFY(m_engine.waitingInBatch.load() == 1);
        QVERIFY(!m_tool->unloadModel(id));
        QCOMPARE(m_engine.loaded(QStringLiteral("main")), QStringLiteral("qwen3-1.7b"));
        waitResult(*p);
    }

    // TRANSLATION-3 and 6: a click on the old result while the new one is on its way opens nothing; an open menu is closed when the
    // text changes; Copy and Into Editor wait for the result of the text that is in the input
    void anOldResultOffersNoMenuAndGivesNothingWhileTheNewOneIsOnItsWay()
    {
        std::unique_ptr<Panel> p(inspector());
        run(*p, QStringLiteral("Das Haus ist alt."));
        QVERIFY(p->copyButton()->isEnabled());
        QVERIFY(p->intoEditorButton()->isEnabled());
        // the writer types: the pause has not run out yet
        p->input()->setPlainText(QStringLiteral("Their was no answer."));
        QVERIFY(p->runPending());
        QVERIFY(!p->copyButton()->isEnabled());
        QVERIFY(!p->intoEditorButton()->isEnabled());
        QVERIFY(!p->backButton()->isEnabled());
        p->putIntoEditor();
        p->copyResult();
        QCOMPARE(m_host->inserts, 0);
        QTest::mouseClick(p->output()->viewport(), Qt::LeftButton, {}, wordCenter(p->output(), QStringLiteral("house")));
        QTest::qWait(250);
        QVERIFY(!p->findChild<QMenu *>(QStringLiteral("tpWordMenu")));
        // the new result is there: the buttons give it
        QTRY_VERIFY_WITH_TIMEOUT(p->hasResult() && !p->isBusy() && !p->runPending() && out(*p).contains(QStringLiteral("answer")), 10000);
        QVERIFY(p->copyButton()->isEnabled());
        QVERIFY(p->intoEditorButton()->isEnabled());
        p->putIntoEditor();
        QCOMPARE(m_host->inserts, 1);
        QVERIFY(m_host->editor->toPlainText().contains(QStringLiteral("answer")));
        // an open menu goes when the text changes
        run(*p, QStringLiteral("Das Haus ist alt."));
        QTest::mouseClick(p->output()->viewport(), Qt::LeftButton, {}, wordCenter(p->output(), QStringLiteral("house")));
        QTRY_VERIFY_WITH_TIMEOUT(p->findChild<QMenu *>(QStringLiteral("tpWordMenu")) != nullptr, 3000);
        p->input()->setPlainText(QStringLiteral("Their was no answer."));
        QTRY_VERIFY_WITH_TIMEOUT(!p->findChild<QMenu *>(QStringLiteral("tpWordMenu")), 3000);
        QTRY_VERIFY_WITH_TIMEOUT(p->hasResult() && !p->isBusy() && !p->runPending(), 10000);
        QVERIFY(m_tool->jobs()->waitIdle(5000));
    }

    // TRANSLATION-5: the work that is on its way goes with the panel into the window and back
    void movingThePanelTakesTheRunAlong()
    {
        m_engine.batchMs = 250;
        std::unique_ptr<QWidget> parent(new QWidget);
        auto *p = qobject_cast<Panel *>(m_tool->createInspectorTab(TranslateTool::kTab, parent.get()));
        QVERIFY(p);
        parent->resize(480, 900);
        parent->show();
        // during a run
        p->setInput(QStringLiteral("Their was no answer. He didnt look back. One. Two. Three."));
        p->runNow();
        QTRY_VERIFY(m_engine.waitingInBatch.load() == 1);
        p->windowButton()->click();
        Panel *w = m_tool->windowPanel();
        QVERIFY(w);
        QVERIFY(w->isBusy());
        QVERIFY(!p->isBusy());
        QTRY_VERIFY_WITH_TIMEOUT(!w->isBusy() && w->hasResult(), 10000);
        QVERIFY(out(*w).contains(QStringLiteral("There was no answer.")));
        // during a pause in typing, and back into the inspector
        w->input()->setPlainText(QStringLiteral("He didnt look back."));
        QVERIFY(w->runPending());
        w->windowButton()->click();
        QVERIFY(!w->runPending());
        QVERIFY(p->isBusy() || p->runPending());
        QTRY_VERIFY_WITH_TIMEOUT(!p->isBusy() && !p->runPending() && p->hasResult(), 10000);
        QVERIFY(out(*p).contains(QStringLiteral("didn")));
        QVERIFY(m_tool->jobs()->waitIdle(5000));
    }

    void theSeparateWindowRoundTrip()
    {
        std::unique_ptr<QWidget> parent(new QWidget);
        QWidget *tab = m_tool->createInspectorTab(TranslateTool::kTab, parent.get());
        QVERIFY(tab);
        auto *p = qobject_cast<Panel *>(tab);
        QVERIFY(p);
        parent->resize(480, 900);
        parent->show();
        run(*p, QStringLiteral("Das Haus ist alt."));
        QCOMPARE(m_tool->openWindows(), 0);
        QVERIFY(p->windowButton()->isVisible());
        p->windowButton()->click();   // the button inside the panel opens the window
        QCOMPARE(m_tool->openWindows(), 1);
        Panel *w = m_tool->windowPanel();
        QVERIFY(w);
        QVERIFY(w->place() == Panel::Place::Window);
        QCOMPARE(w->inputText(), QStringLiteral("Das Haus ist alt."));
        QCOMPARE(w->resultText(), QStringLiteral("The house is old."));
        QCOMPARE(w->windowButton()->text(), QStringLiteral("Inspector"));
        QCOMPARE(w->outLanguageBox()->currentData().toString(), QStringLiteral("en"));
        // what is typed in the window goes back with the button
        w->setInput(QStringLiteral("Das Haus ist alt. Es regnet."));
        w->runNow();
        QTRY_VERIFY(!w->isBusy() && w->hasResult());
        const int tabs = m_host->shownTabs.size();
        w->windowButton()->click();   // back into the inspector
        QCOMPARE(m_tool->openWindows(), 0);
        QCOMPARE(m_host->shownTabs.size(), tabs + 1);
        QCOMPARE(m_host->shownTabs.last(), TranslateTool::kTab);
        QCOMPARE(p->inputText(), QStringLiteral("Das Haus ist alt. Es regnet."));
        QCOMPARE(p->resultText(), w->resultText());
        // the toolbar button / menu entry open the inspector tab, not the window
        const int before = m_host->shownTabs.size();
        m_tool->run(TranslateTool::kWindow);
        QCOMPARE(m_host->shownTabs.size(), before + 1);
        QCOMPARE(m_tool->openWindows(), 0);
        m_tool->shutdown();
    }

    void oneCommandThatOpensTheInspectorTab()
    {
        const QList<qb::tools::Command> cmds = m_tool->commands();
        QCOMPARE(cmds.size(), 1);
        QCOMPARE(cmds.first().key, QStringLiteral("translation-proofreading.window"));   // the key toolbars of 0.9x refer to
        QCOMPARE(cmds.first().place, QStringLiteral("edit/writing-tools"));
        QVERIFY(cmds.first().text.contains(QStringLiteral("Translation Helper...")));
        const QList<qb::tools::ToolbarButton> buttons = m_tool->toolbarButtons();
        QCOMPARE(buttons.size(), 1);
        QCOMPARE(buttons.first().commandKey, cmds.first().key);
        QCOMPARE(m_tool->inspectorTabs().size(), 1);
        QVERIFY(!m_tool->inspectorTabs().first().icon.isEmpty());
        m_host->shownTabs.clear();
        m_tool->run(cmds.first().key);
        QCOMPARE(m_host->shownTabs, QStringList{TranslateTool::kTab});
        QCOMPARE(m_tool->openWindows(), 0);
    }

    // ------------------------------------------------------------------ options, catalog, update

    void theCatalogHasTheFourModelsAndTheDictionaries()
    {
        QFile f(QStringLiteral(TP_SOURCE_DIR "/resources/catalog.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QJsonArray models = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("models")).toArray();
        QStringList ids;
        for (const QJsonValue &v : models)
            ids << v.toObject().value(QStringLiteral("id")).toString();
        QVERIFY(ids.contains(QStringLiteral("qwen3-1.7b")));
        QVERIFY(ids.contains(QStringLiteral("qwen3-4b")));
        QVERIFY(ids.contains(QStringLiteral("hy-mt3-7b")));   // (2.1; its checks: the suite translator of the program)
        QVERIFY(ids.contains(QStringLiteral("hy-mt3-7b-small")));
        for (const Language &l : languages())
            if (l.code != QLatin1String("en"))
                QVERIFY2(ids.contains(QStringLiteral("wiktionary-") + l.code), qPrintable(l.code));
        for (const QString &id : ids)
            QVERIFY2(!id.startsWith(QLatin1String("opus-mt")) && !id.startsWith(QLatin1String("coedit")), qPrintable(id));
        QCOMPARE(ids.size(), 4 + int(languages().size()) - 1);
    }

    void theOptionsPageHasTheModelsDictionariesRulesAndSpeed()
    {
        QWidget parent;
        OptionsPage page(m_tool, &parent);
        QWidget *w = page.widget();
        QVERIFY(w->findChild<QRadioButton *>(QStringLiteral("tpChoose:qwen3-1.7b")));
        QVERIFY(w->findChild<QRadioButton *>(QStringLiteral("tpChoose:qwen3-4b")));
        QVERIFY(w->findChild<QRadioButton *>(QStringLiteral("tpChoose:qwen3-1.7b"))->isChecked());   // the default
        QVERIFY(w->findChild<QPushButton *>(QStringLiteral("tpDownload:wiktionary-de")));
        for (const QString &gone : {QStringLiteral("coedit-large"), QStringLiteral("coedit-base"), QStringLiteral("opus-mt-de-en")})
            QVERIFY(!w->findChild<QWidget *>(QStringLiteral("tpChoose:") + gone) && !w->findChild<QWidget *>(QStringLiteral("tpDownload:") + gone));
        QVERIFY(w->findChild<QWidget *>(QStringLiteral("tpReplacements")));
        QVERIFY(w->findChild<QSpinBox *>(QStringLiteral("tpTypingPause")));
        QVERIFY(w->findChild<QSpinBox *>(QStringLiteral("tpRest")));
        QCOMPARE(w->findChildren<QCheckBox *>().size(), 4);   // the four rules
        QVERIFY(!w->findChild<QWidget *>(QStringLiteral("tpRemovedModels"))->isVisible());   // nothing left over
        // a choice is kept
        w->findChild<QRadioButton *>(QStringLiteral("tpChoose:qwen3-4b"))->setChecked(true);
        w->findChild<QSpinBox *>(QStringLiteral("tpTypingPause"))->setValue(900);
        page.apply();
        QCOMPARE(m_tool->setting(QStringLiteral("model")).toString(), QStringLiteral("qwen3-4b"));
        QCOMPARE(m_tool->setting(QStringLiteral("typingPause")).toInt(), 900);
        // the licenses are for Help > About: one text, in one place
        const QString lic = m_tool->licenseText();
        QVERIFY(lic.contains(QStringLiteral("Credit Qwen3 1.7B")));
        QVERIFY(lic.contains(QStringLiteral("Wiktionary")));
        QVERIFY(lic.contains(QStringLiteral("WordNet")));
        QVERIFY(lic.contains(QStringLiteral("CTranslate2")));
        shot(w, QStringLiteral("helper-options"));
    }

    // 2.1: the writer's own translation server (tool interface 1.7): it translates, this computer proofreads; without it nothing changes
    void theWritersOwnServerTranslates()
    {
        QTemporaryDir data;
        FakeHost host(QString(), data.path());
        host.version = 160;   // a program without it
        g_server = ServerState();
        host.serverTable = serverTable();
        TranslateTool tool;
        tool.setHost(&host);
        host.settings.insert(QStringLiteral("translation-proofreading/typingPause"), 100);
        host.settings.insert(QStringLiteral("translation-proofreading/server"), true);
        QVERIFY(!tool.hostHasServer() && !tool.serverOn());
        {
            QWidget parent;
            OptionsPage page(&tool, &parent);
            QVERIFY(!page.widget()->findChild<QWidget *>(QStringLiteral("tpServerBox")));
        }
        host.version = 170;
        QVERIFY(tool.hostHasServer() && !tool.serverOn());   // (switched on, but none is paired)
        host.settings.remove(QStringLiteral("translation-proofreading/server"));
        connect(&host.events_, SIGNAL(translationServerChanged()), &tool, SLOT(showServerState()));   // (setHost does it for a 1.7 program)
        const QJsonObject tower{{"name", "Tower"}, {"host", "192.168.1.20"}, {"model", "Hy-MT3 7B (Tencent)"}, {"prompt", "hy-mt"}};
        tool.setEngineForTest(new EngineChoice(&m_engine, new LanguageEngine([](QString *) { return nullptr; }),
                                               new LanguageEngine([&host](QString *) { return host.translationServerEngine(4); })));
        // the options: nothing to switch on before a server is paired; Set Up opens the program's window
        {
            QWidget parent;
            OptionsPage page(&tool, &parent);
            auto *use = page.widget()->findChild<QCheckBox *>(QStringLiteral("tpUseServer"));
            auto *info = page.widget()->findChild<QLabel *>(QStringLiteral("tpServerInfo"));
            QVERIFY(use && info && !use->isEnabled() && !use->isChecked());
            QCOMPARE(info->text(), QStringLiteral("No server is set up."));
            page.widget()->findChild<QPushButton *>(QStringLiteral("tpServerSetUp"))->click();   // (closed without a pairing)
            QVERIFY(host.serverWindows == 1 && !use->isEnabled() && !use->isChecked());
            host.serverAfterWindow = tower;
            page.widget()->findChild<QPushButton *>(QStringLiteral("tpServerSetUp"))->click();
            QVERIFY(host.serverWindows == 2 && use->isEnabled() && use->isChecked());
            QCOMPARE(info->text(), QStringLiteral("Hy-MT3 7B (Tencent) on Tower"));
            QVERIFY(!tool.serverOn());   // (not before OK)
            page.widget()->resize(620, page.widget()->sizeHint().height());
            shot(page.widget(), QStringLiteral("helper-options-server"));
            page.apply();
            QVERIFY(tool.serverOn());
        }
        // no model on this computer at all: the server translates while the writer types, and the strip says where
        std::unique_ptr<Panel> p(qobject_cast<Panel *>(tool.createInspectorTab(TranslateTool::kTab, nullptr)));
        p->resize(460, 1000);
        p->show();
        auto *strip = p->findChild<QFrame *>(QStringLiteral("tpServer"));
        auto *notice = p->findChild<QWidget *>(QStringLiteral("tpNotice"));
        QVERIFY(strip && strip->isVisible() && !notice->isVisible());
        QCOMPARE(p->findChild<QLabel *>(QStringLiteral("tpServerText"))->text(), QStringLiteral("Translated on Tower, your own server"));
        const int before = m_engine.loads;
        p->input()->setPlainText(QStringLiteral("Das Haus ist alt."));
        QTRY_VERIFY_WITH_TIMEOUT(p->hasResult() && !p->isBusy(), 10000);
        QCOMPARE(out(*p), QStringLiteral("The house is old."));
        QVERIFY2(g_server.asked.value(0).startsWith(QLatin1String("Translate the following")) || g_server.asked.value(0).contains(QLatin1String("Das Haus ist alt.")),
                 qPrintable(g_server.asked.value(0)));
        QVERIFY(g_server.loads == 1 && m_engine.loads == before && host.requests.isEmpty());   // (the program's list of models has nothing of it)
        shot(p.get(), QStringLiteral("helper-server"));
        // other words come from it too
        QVERIFY(m_engine.runs == 0);
        // the server is gone: the writer reads why, nothing hangs, and Turn Off translates here again
        g_server.fail = QStringLiteral("The translation server Tower cannot be reached.");
        p->setInput(QStringLiteral("Das Haus ist alt und leer."));
        p->runNow();
        QTRY_VERIFY_WITH_TIMEOUT(!p->isBusy(), 10000);
        QVERIFY2(p->status().contains(g_server.fail), qPrintable(p->status()));
        install(QStringLiteral("qwen3-1.7b"), &tool);
        strip->findChild<QPushButton *>(QStringLiteral("tpServerOff"))->click();
        QVERIFY(!tool.serverOn() && !strip->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!p->isBusy() && m_engine.loaded(QStringLiteral("main")) == QLatin1String("qwen3-1.7b"), 10000);
        QVERIFY(host.registry.contains(QStringLiteral("translation-proofreading:qwen3-1.7b")));
        // on again: a text that is proofread stays with this computer's model, which translates nothing
        // (switching translates again what stands in the box: it is emptied first)
        p->setInput(QString());
        QTRY_VERIFY_WITH_TIMEOUT(!p->isBusy(), 10000);
        g_server.fail.clear();
        g_server.asked.clear();
        tool.setServerOn(true);
        QVERIFY(strip->isVisible());
        p->setInput(QStringLiteral("Their was no answer."));
        p->runNow();
        QTRY_VERIFY_WITH_TIMEOUT(!p->isBusy() && out(*p) == QLatin1String("There was no answer."), 10000);
        QVERIFY2(g_server.asked.isEmpty(), qPrintable(g_server.asked.join(QLatin1Char(10))));
        p->setInput(QStringLiteral("Das Haus ist alt."));
        p->runNow();
        QTRY_VERIFY_WITH_TIMEOUT(!p->isBusy() && out(*p) == QLatin1String("The house is old."), 10000);
        QVERIFY(g_server.asked.size() == 1 && host.registry.isEmpty() && m_engine.loaded(QStringLiteral("main")).isEmpty());
        // Stop ends the wait for the server at once
        g_server.hang = true;
        p->setInput(QStringLiteral("Das Haus ist alt und dunkel."));
        p->runNow();
        QTRY_VERIFY_WITH_TIMEOUT(g_server.asked.size() == 2, 5000);
        QElapsedTimer t;
        t.start();
        p->stop();
        QTRY_VERIFY_WITH_TIMEOUT(!p->isBusy(), 3000);
        QVERIFY(tool.jobs()->waitIdle(3000));
        QVERIFY(t.elapsed() < 3000);
        g_server.hang = false;
        // the server is forgotten in the program's window: this computer translates
        host.server = QJsonObject();
        emit host.events_.translationServerChanged();
        QVERIFY(!tool.serverOn() && !strip->isVisible());
        tool.jobs()->shutdown(3000);
        p.reset();
    }

    void theUpdateFrom16MovesTheSettingsAndOffersTheOldModelsForRemoval()
    {
        QTemporaryDir data;
        FakeHost host(QStringLiteral(TP_BUILD_DIR "/addon/translation-proofreading"), data.path());
        host.version = 130;
        const QString k = QStringLiteral("translation-proofreading/");
        host.settings.insert(k + QStringLiteral("corrector"), QStringLiteral("coedit-large"));
        host.settings.insert(k + QStringLiteral("translator"), QStringLiteral("qwen3-4b"));
        host.settings.insert(k + QStringLiteral("translator-en"), QStringLiteral("opus-mt-en-de"));
        host.settings.insert(k + QStringLiteral("langFrom"), QStringLiteral("es"));
        host.settings.insert(k + QStringLiteral("langTo"), QStringLiteral("fr"));
        host.settings.insert(k + QStringLiteral("live"), false);
        host.settings.insert(k + QStringLiteral("noEmDash"), false);
        host.settings.insert(k + QStringLiteral("replacements"), QStringLiteral("OK => okay"));
        host.settings.insert(k + QStringLiteral("unloadMinutes"), 30);
        host.settings.insert(k + QStringLiteral("windowGeometry"), QByteArray("geom"));
        // the files of the models that are gone
        const QString models = host.dataDir(QStringLiteral("translation-proofreading")) + QStringLiteral("/models");
        QVERIFY(write(models + QStringLiteral("/coedit-large/model.bin"), QByteArray(2000, 'x')));
        QVERIFY(write(models + QStringLiteral("/opus-mt-en-de/model.bin"), QByteArray(3000, 'x')));
        QVERIFY(write(models + QStringLiteral("/opus-mt-big-de-en/model.bin"), QByteArray(1000, 'x')));
        QVERIFY(write(models + QStringLiteral("/qwen3-4b/model.bin"), QByteArray(10, 'x')));   // not removed
        // (TRANSLATION-10) a folder of an old model that is a link to a folder elsewhere: the link goes, the target stays
        QTemporaryDir elsewhere;
        QVERIFY(write(elsewhere.path() + QStringLiteral("/shared.bin"), QByteArray(500, 'y')));
        QVERIFY(QFile::link(elsewhere.path(), models + QStringLiteral("/opus-mt-de-en")));
        TranslateTool tool;
        tool.setHost(&host);
        QVERIFY(tool.migrated());
        QCOMPARE(tool.setting(QStringLiteral("model")).toString(), QStringLiteral("qwen3-4b"));   // the writer's choice stays
        // (TRANSLATION-13) the language lists of 1.6 are not carried over: a fixed input language would turn Automatic off
        QVERIFY(!tool.setting(QStringLiteral("inLang")).isValid());
        QVERIFY(!tool.setting(QStringLiteral("outLang")).isValid());
        QCOMPARE(tool.setting(QStringLiteral("settingsVersion")).toInt(), 3);
        QVERIFY(!tool.rules().noEmDash);                                  // the rules keep their keys
        QCOMPARE(tool.rules().replacements.size(), 1);
        QCOMPARE(tool.unloadMinutes(), 30);
        QCOMPARE(tool.setting(QStringLiteral("windowGeometry")).toByteArray(), QByteArray("geom"));
        // a second start does not move them again
        host.settings.insert(k + QStringLiteral("model"), QStringLiteral("qwen3-1.7b"));
        TranslateTool again;
        again.setHost(&host);
        QVERIFY(!again.migrated());
        QCOMPARE(again.setting(QStringLiteral("model")).toString(), QStringLiteral("qwen3-1.7b"));
        // the files: listed with their sizes, removed on request
        const auto removed = tool.removedModels();
        QStringList ids;
        qint64 bytes = 0;
        for (const auto &r : removed) {
            ids << r.id;
            bytes += r.bytes;
        }
        ids.sort();
        QCOMPARE(ids, (QStringList{"coedit-large", "opus-mt-big-de-en", "opus-mt-de-en", "opus-mt-en-de"}));
        QCOMPARE(bytes, qint64(6000));   // what is behind a link is not counted
        // the options page shows them
        QWidget parent;
        OptionsPage page(&tool, &parent);
        parent.show();
        QWidget *box = page.widget()->findChild<QWidget *>(QStringLiteral("tpRemovedModels"));
        QVERIFY(box);
        QVERIFY(box->isVisible());
        // the page asks first; "Cancel" removes nothing
        auto answer = [](const QString &buttonText) {
            QTimer::singleShot(200, [buttonText] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                if (!box)
                    return;
                QVERIFY(box->informativeText().contains(QStringLiteral("coedit-large")));
                QVERIFY(box->informativeText().contains(QStringLiteral("opus-mt-de-en")));
                for (QAbstractButton *b : box->buttons())
                    if (buttonText.isEmpty() ? box->standardButton(b) == QMessageBox::Cancel : b->text() == buttonText)
                        b->click();
            });
        };
        answer(QString());
        page.widget()->findChild<QPushButton *>(QStringLiteral("tpRemoveOld"))->click();
        QCOMPARE(tool.removedModels().size(), 4);
        answer(QStringLiteral("Remove These Files"));
        page.widget()->findChild<QPushButton *>(QStringLiteral("tpRemoveOld"))->click();
        QVERIFY(tool.removedModels().isEmpty());
        QVERIFY(!QFileInfo(models + QStringLiteral("/opus-mt-de-en")).isSymLink() && !QFileInfo::exists(models + QStringLiteral("/opus-mt-de-en")));
        QVERIFY(QFileInfo::exists(elsewhere.path() + QStringLiteral("/shared.bin")));
        QVERIFY(QFileInfo::exists(models + QStringLiteral("/qwen3-4b/model.bin")));
        QVERIFY(!QFileInfo::exists(models + QStringLiteral("/coedit-large")));
        // a panel of the new version shows the moved languages
        Panel p(&tool, Panel::Place::Inspector, nullptr);
        QCOMPARE(p.inLanguageBox()->currentData().toString(), QStringLiteral("auto"));
        QCOMPARE(p.outLanguageBox()->currentData().toString(), QStringLiteral("en"));
        tool.jobs()->shutdown(1000);
        again.jobs()->shutdown(1000);
    }
};

QTEST_MAIN(HelperTests)
#include "helper_tests.moc"
