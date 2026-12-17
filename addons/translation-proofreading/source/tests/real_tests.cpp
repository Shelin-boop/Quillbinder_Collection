// The real engine with a real model (Qwen3 1.7B): the run through the program's registry that stood still (item 144), Stop in
// the middle of a run, proofreading in each of the eleven languages with one fixed sentence each (the quality is looked at,
// not asserted: the lines "MEASURE" and "PROOF" are what the report quotes), a translation and the times.
// TP_REAL_MODEL is the folder of the model's files; without it every check here is skipped.
#include "FakeHost.h"
#include "TranslateTool.h"
#include "Work.h"

#include <QElapsedTimer>
#include <QFile>
#include <QtTest>

using namespace tp;

class RealTests : public QObject
{
    Q_OBJECT
    QTemporaryDir m_data;
    FakeHost *m_host = nullptr;
    TranslateTool *m_tool = nullptr;
    ModelFiles m_files;

    Request base(const QString &text) const
    {
        Request r;
        r.text = text;
        r.model = m_files;
        r.modelTitle = QStringLiteral("Qwen3 1.7B");
        r.engine = m_tool->engine(nullptr);
        r.threads = 2;
        r.beam = 1;
        return r;
    }

private slots:
    void initTestCase()
    {
        QLocale::setDefault(QLocale::c());
        const QString src = qEnvironmentVariable("TP_REAL_MODEL");
        if (src.isEmpty() || !QFileInfo(src + QStringLiteral("/model.bin")).exists())
            QSKIP("TP_REAL_MODEL is not set");
        m_host = new FakeHost(QStringLiteral(TP_BUILD_DIR "/addon/translation-proofreading"), m_data.path());
        m_host->version = 130;   // the program's registry: the path of item 144
        m_tool = new TranslateTool;
        m_tool->setHost(m_host);
        const QString dir = m_tool->store()->modelsDir() + QStringLiteral("/qwen3-1.7b");
        QDir().mkpath(dir);
        for (const QFileInfo &f : QDir(src).entryInfoList(QDir::Files))
            QFile::link(f.absoluteFilePath(), dir + QLatin1Char('/') + f.fileName());
        QFile ok(dir + QStringLiteral("/checked.txt"));
        QVERIFY(ok.open(QIODevice::WriteOnly));
        ok.write("checked\n");
        ok.close();
        m_files = m_tool->store()->files(QStringLiteral("qwen3-1.7b"));
        QVERIFY(!m_files.dir.isEmpty());
        QVERIFY(m_tool->engine(nullptr));
    }
    void cleanupTestCase()
    {
        if (m_tool)
            m_tool->shutdown();
        delete m_tool;
        delete m_host;
    }

    // several sentences, one at a time, through the registry: this stood still after the first batch
    void aRunOfSeveralBatchesEnds()
    {
        Request r = resolveRequest(base(QStringLiteral("Their was no answer. He didnt look back. It was late and they left.")));
        r.to = QStringLiteral("en");
        r.from = QStringLiteral("en");
        r = resolveRequest(r);
        auto cancel = std::make_shared<std::atomic_bool>(false);
        QElapsedTimer t;
        t.start();
        QStringList says;
        auto future = std::async(std::launch::async, [&] {
            return runRequest(r, cancel, [&](const QString &s, int, int) { says << s; });
        });
        QVERIFY2(future.wait_for(std::chrono::seconds(240)) == std::future_status::ready, "the run stands still");
        const Outcome o = future.get();
        QVERIFY2(o.ok, qPrintable(o.error));
        QVERIFY(!o.units.isEmpty());
        qInfo().noquote() << "MEASURE first run with loading of the model:" << t.elapsed() << "ms," << o.sentToModel << "sentences sent";
        QString first;
        for (const Unit &u : o.units)
            first += u.raw + QLatin1Char(' ');
        qInfo().noquote() << "PROOF run of three sentences:" << first.trimmed();
        // the second run: the model is loaded
        t.restart();
        const Outcome o2 = runRequest(r, cancel, [](const QString &, int, int) {});
        QVERIFY(o2.ok);
        qInfo().noquote() << "MEASURE the same run, model loaded:" << t.elapsed() << "ms for" << o2.sentToModel << "sentences";
    }

    // Stop between two batches: the run ends at once and says so
    void stopInTheMiddleOfARun()
    {
        Request r = resolveRequest(base(QStringLiteral("One day we left. Then we came back. It rained. The sun came out. We slept. We woke. "
                                                       "The night was long. The day was short. We ate. We drank.")));
        auto cancel = std::make_shared<std::atomic_bool>(false);
        int steps = 0;
        QElapsedTimer t;
        t.start();
        const Outcome o = runRequest(r, cancel, [&](const QString &, int done, int) {
            if (done >= 2 && ++steps == 1)
                cancel->store(true);
        });
        QVERIFY(o.cancelled || !o.ok);
        qInfo().noquote() << "MEASURE stopped after" << t.elapsed() << "ms";
        // the next run works
        cancel->store(false);
        Request r2 = resolveRequest(base(QStringLiteral("Their was no answer.")));
        QVERIFY(runRequest(r2, cancel, [](const QString &, int, int) {}).ok);
    }

    // proofreading in the eleven languages: one sentence with one error each; what comes back is printed
    void proofreadingInEveryLanguage_data()
    {
        QTest::addColumn<QString>("lang");
        QTest::addColumn<QString>("text");
        QTest::newRow("en") << "en" << "The old man walkd slowly down the road, and nobody saw him go.";
        QTest::newRow("de") << "de" << "Der alte Mann ging langsam die Strasse hinunter, und niemand sa ihn gehen.";
        QTest::newRow("es") << "es" << "El viejo caminaba despacio por la calle y nadie lo bio marcharse.";
        QTest::newRow("fr") << "fr" << "Le vieil homme descendait lentement la rue, et personne ne le vi partir.";
        QTest::newRow("pt") << "pt" << "O velho caminhava devagar pela rua e ninguem o viu partir.";
        QTest::newRow("it") << "it" << "Il vecchio camminava lentamente per la strada e nessuno lo vide andar via via.";
        QTest::newRow("ru") << "ru" << "Старик медленно шёл по дороге, и никто не видил, как он ушёл.";
        QTest::newRow("id") << "id" << "Pria tua itu berjalan perlahan di jalan, dan tidak ada yang melihatnya pergii.";
        QTest::newRow("tr") << "tr" << "Yaşlı adam yolda yavaşça yürüdü ve kimse gittiğini görmedi";
        QTest::newRow("pl") << "pl" << "Starzec szedł powoli drogą i nikt nie widzial, jak odszedł.";
        QTest::newRow("nl") << "nl" << "De oude man liep langzaam over de weg en niemand zag hem gann.";
    }
    void proofreadingInEveryLanguage()
    {
        QFETCH(QString, lang);
        QFETCH(QString, text);
        Request r = base(text);
        r.from = lang;
        r.to = lang;
        r = resolveRequest(r);
        QCOMPARE(r.task, Task::Proofread);
        auto cancel = std::make_shared<std::atomic_bool>(false);
        QElapsedTimer t;
        t.start();
        const Outcome o = runRequest(r, cancel, [](const QString &, int, int) {});
        QVERIFY2(o.ok, qPrintable(o.error));
        QString result;
        for (const Unit &u : o.units)
            result += u.segments.isEmpty() ? u.raw : u.raw;
        qInfo().noquote() << QStringLiteral("PROOF %1 (%2 ms): %3 -> %4").arg(lang).arg(t.elapsed()).arg(text, result);
        QVERIFY(!result.isEmpty());
    }

    void translatesBetweenLanguages()
    {
        auto cancel = std::make_shared<std::atomic_bool>(false);
        Request r = base(QStringLiteral("Das Haus ist alt und der Garten ist gross."));
        r.from = QStringLiteral("de");
        r.to = QStringLiteral("en");
        r = resolveRequest(r);
        QCOMPARE(r.task, Task::Translate);
        QElapsedTimer t;
        t.start();
        const Outcome o = runRequest(r, cancel, [](const QString &, int, int) {});
        QVERIFY2(o.ok, qPrintable(o.error));
        QString result;
        for (const Unit &u : o.units)
            result += u.raw;
        qInfo().noquote() << QStringLiteral("TRANSLATE de to en (%1 ms): %2").arg(t.elapsed()).arg(result);
        QVERIFY(result.contains(QStringLiteral("house"), Qt::CaseInsensitive));
        // a single word
        Request w = base(QStringLiteral("Haus"));
        w.from = QStringLiteral("de");
        w.to = QStringLiteral("en");
        w = resolveRequest(w);
        t.restart();
        const Outcome ow = runRequest(w, cancel, [](const QString &, int, int) {});
        QVERIFY2(ow.ok, qPrintable(ow.error));
        qInfo().noquote() << QStringLiteral("MEASURE single word de to en (%1 ms): %2").arg(t.elapsed()).arg(ow.main);
        QVERIFY(ow.single);
    }
};

QTEST_MAIN(RealTests)
#include "real_tests.moc"
