// 0.114.0 (point 6 of the version: Read Aloud): the voices of the language shown on the page are fetched whenever they are missing, Read
// Aloud starts with the program's language, the page says what is missing and why nothing is measured, "Measure", a reading measures the
// speed by the way, a speed test is shown and taken up again. With the fake libqbai of v0990h and a small download server; nothing is
// asked from the internet.
//
//   xvfb-run -a ./qb_v0114r_tests /tmp/shots
#include "engine_names.h"
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/ReadAloud.h"
#include "core/SystemMemory.h"
#include "core/Zip.h"
#include "ui/AiDownloads.h"
#include "ui/Language.h"
#include "ui/ReadAloudController.h"
#include "ui/ReadAloudPage.h"
#include "ui/TextEditor.h"

#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLibrary>
#include <QLocale>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QStyleFactory>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;
using namespace qb::readaloud;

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
static bool waitFor(const std::function<bool()> &cond, int ms = 20000)
{
    QElapsedTimer t;
    t.start();
    while (!cond() && t.elapsed() < ms)
        QTest::qWait(10);
    return cond();
}
static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(data);
}
static QString sha(const QByteArray &d) { return QString::fromLatin1(QCryptographicHash::hash(d, QCryptographicHash::Sha256).toHex()); }

static QByteArray wavFile(int rate, int samples)
{
    QByteArray d;
    auto le = [&](quint32 v, int n) { for (int i = 0; i < n; ++i) d.append(char((v >> (8 * i)) & 0xff)); };
    d += "RIFF"; le(36 + samples * 2, 4); d += "WAVEfmt "; le(16, 4); le(1, 2); le(1, 2); le(rate, 4); le(rate * 2, 4); le(2, 2); le(16, 2);
    d += "data"; le(samples * 2, 4);
    for (int i = 0; i < samples; ++i) le(quint16(qint16(3000 * ((i / 20) % 2 ? 1 : -1))), 2);
    return d;
}

// ------------------------------------------------------------------ the download server: what it was asked for, what it refuses, what it
// answers later (`held`, until release())
class Server : public QTcpServer
{
public:
    QMap<QString, QByteArray> files;
    QSet<QString> refused, held;
    QStringList log;
    Server()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = nextPendingConnection()) {
                auto buf = std::make_shared<QByteArray>();
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
                connect(s, &QTcpSocket::readyRead, this, [this, s, buf] {
                    buf->append(s->readAll());
                    if (!buf->contains("\r\n\r\n"))
                        return;
                    const QString key = QString::fromLatin1(buf->split(' ').value(1)).mid(1);
                    log << key;
                    if (held.contains(key))
                        m_waiting << qMakePair(QPointer<QTcpSocket>(s), key);
                    else
                        answer(s, key);
                });
            }
        });
    }
    void release()
    {
        held.clear();
        const auto waiting = m_waiting;
        m_waiting.clear();
        for (const auto &w : waiting)
            if (w.first)
                answer(w.first, w.second);
    }
    int asked(const QString &part) const { return int(log.filter(part).size()); }

private:
    void answer(QTcpSocket *s, const QString &key)
    {
        const bool ok = files.contains(key) && !refused.contains(key);
        const QByteArray body = ok ? files.value(key) : QByteArray("<html>try again later</html>");
        s->write((ok ? QByteArray("HTTP/1.1 200 OK") : QByteArray("HTTP/1.1 503 Service Unavailable")) + "\r\nContent-Length: "
                 + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
        s->flush();
        s->disconnectFromHost();
    }
    QList<QPair<QPointer<QTcpSocket>, QString>> m_waiting;
};

static Server *server = nullptr;
static const QString kQwen = QStringLiteral("qwen3-tts-0.6b-q8");

static void installQwen()
{
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(kQwen);
    for (const ai::CatalogFile &f : m->files)
        writeFile(ai::modelDir(kQwen) + QLatin1Char('/') + f.name, server->files.value(f.asset));
    writeFile(ai::modelDir(kQwen) + QStringLiteral("/.checked"), "checked\n");
}
static void removePacks()
{
    for (const char *l : {"en", "de"}) {
        const QString lang = QLatin1String(l);
        QDir(ai::modelDir(voicePackId(lang))).removeRecursively();
        QDir(ai::modelDir(stylePackId(lang))).removeRecursively();
        QDir(voicesDir(lang)).removeRecursively();
        QDir(stylesDir(lang)).removeRecursively();
    }
}
static void forgetSpeed() { QSettings().remove(QStringLiteral("readaloud/measured")); }
static double speedNow() { return measuredSpeed(kQwen, QStringLiteral("cpu")); }

// the page as the writer has it: the engine is looked at before anything is checked
struct Page {
    ReadAloudPage *w;
    explicit Page(bool show = true) : w(new ReadAloudPage)
    {
        w->resize(760, 900);
        if (show)
            w->show();
        waitFor([] { return ai::Engine::instance().isPrepared(); });
    }
    ~Page() { delete w; }
    QString state() const { return w->findChild<QLabel *>(QStringLiteral("raState"))->text(); }
    QString speed() const { return w->findChild<QLabel *>(QStringLiteral("raSpeed"))->text(); }
    QString below() const { return w->findChild<QLabel *>(QStringLiteral("raAvailability"))->text(); }
    QComboBox *language() const { return w->findChild<QComboBox *>(QStringLiteral("raLanguage")); }
    void choose(const QString &lang) { language()->setCurrentIndex(language()->findData(lang)); }
    QPushButton *measure() const { return w->findChild<QPushButton *>(QStringLiteral("raMeasure")); }
    QPushButton *cancel() const { return w->findChild<QPushButton *>(QStringLiteral("raSpeedCancel")); }
    void shot(const QString &name) const { QTest::qWait(60); w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png")); }
};

static bool idle() { return !AiDownloads::instance().busy() && Session::shared().state() == Session::Idle && !Session::shared().measuring(); }
static void setChoices(const QString &language)
{
    Settings s = Settings::defaults(false);
    s.language = language;
    s.device = QStringLiteral("cpu");
    Config::instance().set(s);
}

// ================================================================================================ the figures of a reading

static ReadingSpeed reading(double ratio, int sentences, double each = 4.0)
{
    ReadingSpeed r;
    for (int i = 0; i < sentences; ++i)
        r.add(ratio * each, each);
    return r;
}
static void readingFigures()
{
    std::printf("---- what a reading tells about the speed\n");
    const QString id = QStringLiteral("m"), dev = QStringLiteral("cpu");
    auto start = [&](double figure) {
        QSettings().remove(QStringLiteral("readaloud/measured"));
        if (figure > 0)
            rememberSpeed(id, dev, figure);
    };
    auto read = [&](const ReadingSpeed &r) { return learnSpeed(id, dev, r, measuredSpeed(id, dev), true); };
    ReadingSpeed r = reading(0.5, 9);
    r.add(200, 4);
    check(qAbs(r.ratio() - 0.5) < 1e-9, QStringLiteral("one sentence that took fifty times as long does not move the figure"), QString::number(r.ratio()));
    r = reading(0.6, 3, 5.0);
    for (int i = 0; i < 8; ++i)
        r.add(0.6, 0.3);   // ("Yes." again and again: the work around it counts for more than its sound)
    check(qAbs(r.ratio() - 0.6) < 1e-9, QStringLiteral("... nor a row of very short ones"), QString::number(r.ratio()));
    r.clear();
    r.add(0, 3);
    r.add(2, 0);
    check(r.sentences() == 0 && r.ratio() == 0 && !read(r), QStringLiteral("nothing heard: no figure"));

    start(0);
    check(learnSpeed(id, dev, reading(0.4, 1), 0, false) && qAbs(measuredSpeed(id, dev) - 0.4) < 1e-9,
          QStringLiteral("no figure yet and a fast reading: it is there after the first sentence that counts, while the reading goes on"));
    start(0);
    check(!learnSpeed(id, dev, reading(2.0, 4), 0, false) && !learnSpeed(id, dev, reading(2.0, 4), 0, true) && measuredSpeed(id, dev) == 0,
          QStringLiteral("no figure yet and four slow sentences: too little to call the model slow"));
    check(learnSpeed(id, dev, reading(2.0, 5), 0, false) && measuredSpeed(id, dev) > 1, QStringLiteral("... five of them are enough"));

    start(0.5);
    check(read(reading(0.7, 4)) && qAbs(measuredSpeed(id, dev) - 0.7) < 1e-9, QStringLiteral("a figure that stays below 1 is brought up to date"));
    check(!learnSpeed(id, dev, reading(0.4, 4), 0.7, false), QStringLiteral("... at the end of the reading, not in the middle of it"));
    start(0.5);
    check(!read(reading(3.0, 20)) && measuredSpeed(id, dev) == 0.5, QStringLiteral("fast so far and one slow reading: Automatic keeps its engine"));
    check(read(reading(3.0, 20)) && measuredSpeed(id, dev) == 3.0, QStringLiteral("... the second slow one in a row counts"));
    start(0.5);
    read(reading(3.0, 20));
    read(reading(0.5, 20));
    check(!read(reading(3.0, 20)) && measuredSpeed(id, dev) == 0.5, QStringLiteral("... and a fast one between them begins the count anew"));
    start(0.5);
    check(!read(reading(1.05, 20)) && !read(reading(1.05, 20)) && measuredSpeed(id, dev) == 0.5, QStringLiteral("hardly slower than real time: nothing changes"));
    start(2.0);
    check(!read(reading(0.5, 3)) && read(reading(0.5, 6)) && measuredSpeed(id, dev) == 0.5,
          QStringLiteral("slow so far and clearly fast now: changed at the end of one reading of five sentences or more"));
    start(0);
}

// ================================================================================================ the first language

static void firstLanguage()
{
    std::printf("---- the language Read Aloud starts with\n");
    QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));   // (a German computer: German numbers, whatever the program's language)
    setProgramLanguage(QStringLiteral("en"));
    check(effectiveLanguage(Settings()) == QLatin1String("en"), QStringLiteral("German numbers and the English program: Read Aloud starts in English"), effectiveLanguage(Settings()));
    setProgramLanguage(QStringLiteral("de"));
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    check(effectiveLanguage(Settings()) == QLatin1String("de"), QStringLiteral("English numbers and the German program: in German"));
    Settings chosen;
    chosen.language = QStringLiteral("en");
    check(effectiveLanguage(chosen) == QLatin1String("en"), QStringLiteral("a language that was chosen stays"));
    qputenv("QB_LANGUAGE", "en");
    language::install();
    check(programLanguage() == QLatin1String("en"), QStringLiteral("the program tells its language when it starts"), programLanguage());

    // an update: somebody read in German without ever having chosen a language (the English program, German numbers)
    QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));
    auto fresh = [] {
        QSettings q;
        q.remove(QStringLiteral("readaloud"));
        q.setValue(QStringLiteral("readaloud/language"), QString());
        q.setValue(QStringLiteral("readaloud/presetId"), QStringLiteral("builtin:de:female1:calm"));
    };
    installQwen();
    removePacks();
    writeFile(voicesDir(QStringLiteral("de")) + QStringLiteral("/female1-neutral.wav"), wavFile(24000, 2400));
    fresh();
    Config::instance().reload();
    check(Config::instance().get().language == QLatin1String("de") && QSettings().value(QStringLiteral("readaloud/language")).toString() == QLatin1String("de"),
          QStringLiteral("an update keeps the voice of somebody who read in German without choosing it"), Config::instance().get().language);
    removePacks();
    fresh();
    Config::instance().reload();
    const Settings now = Config::instance().get();
    check(now.language.isEmpty() && effectiveLanguage(now) == QLatin1String("en"), QStringLiteral("whoever could not read in German starts in the program's language"), now.language);
    check(!now.presetId.contains(QLatin1String(":de:")), QStringLiteral("... with the same voice in that language"), now.presetId);
    writeFile(voicesDir(QStringLiteral("de")) + QStringLiteral("/female1-neutral.wav"), wavFile(24000, 2400));
    Config::instance().reload();
    check(Config::instance().get().language.isEmpty(), QStringLiteral("... and this is looked at once, not at every start"));
    removePacks();
    QSettings().remove(QStringLiteral("readaloud"));
}

// ================================================================================================ the voices

static void voices()
{
    std::printf("---- missing voices come by themselves\n");
    AiDownloads &dl = AiDownloads::instance();
    Session &session = Session::shared();
    const QString en = QStringLiteral("en"), de = QStringLiteral("de");
    // the writer's PC of 2026-12-30: the model is there, English is shown, no voices of it
    installQwen();
    removePacks();
    forgetSpeed();
    QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));
    setProgramLanguage(en);
    setChoices(QString());
    server->log.clear();
    server->held = {QStringLiteral("voices-en.zip")};
    {
        Page p(false);
        QTest::qWait(150);
        check(server->log.isEmpty() && dl.requests() == 0, QStringLiteral("File > Options alone asks nothing from the internet, only its page Read Aloud does"), server->log.join(QLatin1Char(' ')));
        check(p.state().contains(QLatin1String("missing")) && !p.state().contains(QLatin1String("Ready")), QStringLiteral("without voices the page does not say Ready"), p.state());
        p.w->show();
        check(p.language()->currentData().toString() == en, QStringLiteral("the page shows the program's language"));
        check(waitFor([] { return server->asked(QStringLiteral("voices-en")) == 1; }), QStringLiteral("the page is opened: the missing voices are fetched"), server->log.join(QLatin1Char(' ')));
        check(p.state() == QLatin1String("The voices for English are being downloaded. Read Aloud can read as soon as they are there."),
              QStringLiteral("... and it says so"), p.state());
        check(p.speed() == QLatin1String("Not measured yet: the voices are missing.") && !p.measure()->isEnabled(),
              QStringLiteral("the speed line says why nothing is measured"), p.speed());
        const auto *cancel = p.w->findChild<QPushButton *>(QStringLiteral("aiRowCancel"));
        check(cancel && cancel->isVisible(), QStringLiteral("... with a Cancel button from the start, before the server has answered"));
        p.shot(QStringLiteral("voices-coming"));
        server->release();
        check(waitFor([&] { return p.state() == QLatin1String("Ready: press Play on the Read Aloud toolbar."); }), QStringLiteral("they are there: Ready"), p.state());
        check(p.below().isEmpty(), QStringLiteral("... and \"Voice not installed yet.\" at the bottom of the page is gone"), p.below());
        check(waitFor([&] { return p.speed().startsWith(QLatin1String("Faster than real time")); }), QStringLiteral("the speed is measured by itself then"), p.speed());
        check(waitFor([&] { return stylePackInstalled(en) && idle(); }) && server->log == QStringList({QStringLiteral("voices-en.zip"), QStringLiteral("styles-en.zip")}),
              QStringLiteral("the styles follow; nothing of another language is fetched"), server->log.join(QLatin1Char(' ')));
        p.shot(QStringLiteral("ready"));
        // the other language
        p.choose(de);
        check(waitFor([&] { return stylePackInstalled(de) && idle(); }) && server->asked(QStringLiteral("voices-de")) == 1, QStringLiteral("another language chosen: its voices come"),
              server->log.join(QLatin1Char(' ')));
        // somebody removes the voices of a language by hand (not in the same moment as the last download ends: its look at what is still
        // missing, a moment after its end, has to be over, or it finds the voices gone and fetches them, as it should)
        QTest::qWait(100);
        server->log.clear();
        ai::removeModel(*voicePackModel(de));
        QDir(voicesDir(de)).removeRecursively();
        dl.notifyChanged();
        QTest::qWait(150);
        check(server->log.isEmpty(), QStringLiteral("voices that were removed by hand do not come back at once"), server->log.join(QLatin1Char(' ')));
        waitFor(idle);
    }

    std::printf("---- a download that did not work, or was stopped\n");
    removePacks();
    server->log.clear();
    server->refused = {QStringLiteral("voices-en.zip"), QStringLiteral("styles-en.zip")};
    {
        Page p;
        check(waitFor([&] { return p.state().contains(QLatin1String("The download failed")); }) && p.state().contains(QLatin1String("503"))
                  && p.state().endsWith(QLatin1String("Press Measure to download them.")),
              QStringLiteral("a download that did not work is told, with its reason and what to do"), p.state());
        QTest::qWait(400);
        check(server->log.size() == 1, QStringLiteral("... and is not tried over and over"), server->log.join(QLatin1Char(' ')));
        check(p.measure()->isEnabled() && p.measure()->isVisible(), QStringLiteral("... Measure can be pressed"));
        const auto *rowMessage = p.w->findChild<QLabel *>(QStringLiteral("aiRowMessage"));
        check(rowMessage && rowMessage->text().isEmpty(), QStringLiteral("... the reason stands on the page once, not twice"), rowMessage ? rowMessage->text() : QString());
        p.shot(QStringLiteral("voices-failed"));
        server->refused.clear();
        server->held = {QStringLiteral("voices-en.zip")};
        p.measure()->click();
        check(waitFor([] { return server->log.size() == 2; }), QStringLiteral("Measure fetches them again"));
        dl.cancel();
        check(waitFor([&] { return p.state().contains(QLatin1String("their download was stopped")); }), QStringLiteral("the writer stops it: the page says so"), p.state());
        QTest::qWait(300);
        check(server->log.size() == 2 && !dl.busy(), QStringLiteral("... and nothing else begins, the styles neither"), server->log.join(QLatin1Char(' ')));
        server->release();
    }
    {
        Page p;
        check(waitFor([&] { return p.state().startsWith(QLatin1String("Ready")) && stylePackInstalled(en) && idle(); }), QStringLiteral("the page is opened again: they come now"), p.state());
    }

    std::printf("---- beside other downloads\n");
    removePacks();
    server->log.clear();
    server->held = {QStringLiteral("t-other.bin")};
    dl.download(QStringLiteral("t-other"));
    {
        Page p;
        check(waitFor([&] { return p.state() == QLatin1String("The voices for English are missing. Their download begins after the one that is running now."); }),
              QStringLiteral("another download runs: the page says that the voices come after it"), p.state());
        server->held = {QStringLiteral("voices-en.zip")};
        const auto held = server->held;
        server->release();   // (the other one goes on ...)
        server->held = held; // (... and the voices wait)
        check(waitFor([&] { return p.state().contains(QLatin1String("are being downloaded")); }), QStringLiteral("... then they are on their way"), p.state());
        server->release();
        check(waitFor([&] { return p.state().startsWith(QLatin1String("Ready")) && stylePackInstalled(en) && idle(); }), QStringLiteral("... and come"), p.state());
    }
    // the model itself is downloaded while the page shows another language than the settings
    removePacks();
    QDir(ai::modelDir(kQwen)).removeRecursively();
    server->log.clear();
    setChoices(de);
    {
        Page p;
        p.choose(en);
        check(p.state() == QLatin1String("The model is not installed yet: download it above."), QStringLiteral("(no model)"), p.state());
        dl.download(kQwen);
        check(waitFor([&] { return p.state().startsWith(QLatin1String("Ready")) && stylePackInstalled(en) && idle(); }) && server->asked(QStringLiteral("-de")) == 0,
              QStringLiteral("a model is downloaded: the voices of the language that the page shows follow, not the ones of the settings"), server->log.join(QLatin1Char(' ')));
    }
    waitFor(idle);

    std::printf("---- Play without voices\n");
    setChoices(en);
    removePacks();
    server->log.clear();
    server->held = {QStringLiteral("voices-en.zip")};
    {
        TextEditor editor;
        editor.document()->setPlainText(QStringLiteral("One sentence. And another one."));
        editor.moveCursor(QTextCursor::Start);
        Controller c(nullptr, [&editor] { return &editor; });
        QStringList said;
        QObject::connect(&c, &Controller::message, &editor, [&said](const QString &t) { said << t; });
        c.playPause();
        check(waitFor([] { return server->asked(QStringLiteral("voices-en")) == 1; }) && said.value(0).startsWith(QLatin1String("The voices for English are being downloaded.")),
              QStringLiteral("Play fetches them, and the bottom line says so"), said.join(QLatin1Char('|')));
        check(session.state() == Session::Idle, QStringLiteral("... nothing is read yet"));
        server->release();
        check(waitFor([&] { return said.size() == 2; }) && said.value(1) == QLatin1String("The voices are there: press Play."), QStringLiteral("... and it tells when they are there"), said.join(QLatin1Char('|')));
        c.playPause();
        check(waitFor([&] { return session.state() == Session::Playing; }), QStringLiteral("Play reads now"), said.join(QLatin1Char('|')) + QString::number(session.state()));
        c.stopReading();
        waitFor(idle);
        // ... and when it does not work
        removePacks();
        server->refused = {QStringLiteral("voices-en.zip")};
        said.clear();
        c.playPause();
        check(waitFor([&] { return said.size() == 2; }) && said.value(1).contains(QLatin1String("The download failed")), QStringLiteral("a download that does not work is told, too"), said.join(QLatin1Char('|')));
        server->refused.clear();
        c.playPause();
        check(waitFor([&] { return said.size() == 4 && voicePackInstalled(en); }), QStringLiteral("... and the next Play tries again"), said.join(QLatin1Char('|')));
        waitFor([] { return stylePackInstalled(QStringLiteral("en")) && idle(); });
    }
}

// ================================================================================================ the speed line

static void speedLine()
{
    std::printf("---- the speed test on the page\n");
    Session &session = Session::shared();
    setChoices(QStringLiteral("en"));
    forgetSpeed();
    const Settings s = Config::instance().get();
    QString err;
    const QString text = QStringLiteral("The first sentence of a text. The second sentence is here. A third one follows it. And a fourth one ends it.");

    // "Measure"
    {
        Page p;
        QTest::qWait(100);
        check(p.speed() == QLatin1String("Not measured yet.") && p.measure()->isEnabled() && p.cancel()->isHidden(), QStringLiteral("opening the page starts no test by itself"), p.speed());
        qputenv("QBAI_FAKE_SLOW_MS", "20");
        p.measure()->click();
        check(p.speed().startsWith(QLatin1String("Measuring the speed")) && p.measure()->isHidden() && p.cancel()->isVisible(), QStringLiteral("Measure starts one; Cancel takes its place"), p.speed());
        p.shot(QStringLiteral("measuring"));
        p.cancel()->click();
        check(p.speed() == QLatin1String("Not measured yet.") && p.measure()->isVisible() && !session.testOwed(kQwen, QStringLiteral("cpu")), QStringLiteral("Cancel ends it for good"), p.speed());
        p.measure()->click();
    }
    // the page is closed and opened again while it runs
    {
        Page p;
        check(session.measuring() && p.speed().startsWith(QLatin1String("Measuring the speed")) && p.cancel()->isVisible(), QStringLiteral("opened again while the test runs: the page shows it"), p.speed());
        // Play ends it; when the reading is over, the test is made up for
        check(session.start(text, 0, s, &err) && !session.measuring(), QStringLiteral("a reading goes first"), err);
        check(p.speed().contains(QLatin1String("Read Aloud is reading or paused. Press Stop first.")) && !p.measure()->isEnabled()
                  && p.measure()->toolTip() == Session::busyText(),
              QStringLiteral("... and the speed line says why nothing is measured"), p.speed());
        p.shot(QStringLiteral("not-measured-reading"));
        session.stop();
        check(session.measuring() && p.speed().startsWith(QLatin1String("Measuring the speed")), QStringLiteral("nothing is read any more: the test goes on by itself"), p.speed());
        qunsetenv("QBAI_FAKE_SLOW_MS");
        check(waitFor([&] { return p.speed().startsWith(QLatin1String("Faster than real time")); }), QStringLiteral("... to its end"), p.speed());
    }
    // a page that is closed when the reading ends takes it up when it is opened
    forgetSpeed();
    qputenv("QBAI_FAKE_SLOW_MS", "20");
    session.measureSpeed(s, &err);
    session.start(text, 0, s, &err);
    session.stop();
    check(!session.measuring(), QStringLiteral("without the page nothing is measured behind the writer's back"));
    {
        Page p;
        check(waitFor([&] { return session.measuring(); }, 3000), QStringLiteral("... the page is opened: the test that Play ended is taken up again"), p.speed());
        session.cancelMeasure();
    }
    // a choice made while a reading is paused
    qunsetenv("QBAI_FAKE_SLOW_MS");
    session.start(text, 0, s, &err);
    waitFor([&] { return session.state() == Session::Playing; });
    session.pause();
    forgetSpeed();
    {
        Page p;
        QComboBox *device = p.w->findChild<QComboBox *>(QStringLiteral("raDevice"));
        device->setCurrentIndex(device->findData(QStringLiteral("auto")));
        check(p.speed() == QLatin1String("Not measured yet: Read Aloud is reading or paused. Press Stop first."), QStringLiteral("a reading is paused: said as well"), p.speed());
        session.stop();
        check(waitFor([&] { return p.speed().startsWith(QLatin1String("Faster than real time")); }), QStringLiteral("... Stop, and the choice made meanwhile is measured"), p.speed());
    }
    waitFor(idle);
    // a test that did not work
    forgetSpeed();
    qputenv("QBAI_FAKE_SYNTH_FAIL", "1");
    {
        Page p;
        p.measure()->click();
        check(waitFor([&] { return p.speed().startsWith(QLatin1String("The speed test failed:")); }) && p.speed().contains(QLatin1String("cannot speak now")),
              QStringLiteral("a test that did not work says why"), p.speed());
    }
    qunsetenv("QBAI_FAKE_SYNTH_FAIL");
    {
        Page p;
        check(p.speed().startsWith(QLatin1String("The speed test failed:")), QStringLiteral("... also when the page is opened again"), p.speed());
        p.shot(QStringLiteral("test-failed"));
        p.measure()->click();
        check(waitFor([&] { return p.speed().startsWith(QLatin1String("Faster than real time")); }), QStringLiteral("... until the next one"), p.speed());
    }
}

// ================================================================================================ a reading measures

static void readingMeasures()
{
    std::printf("---- a reading measures the speed by the way\n");
    Session &session = Session::shared();
    setChoices(QStringLiteral("en"));
    const Settings s = Config::instance().get();
    const QString text = QStringLiteral("The first sentence of a text. The second sentence is here. A third one follows it. And a fourth one ends it.");
    QString err;
    forgetSpeed();
    Session::forgetModels();
    qputenv("QBAI_FAKE_FIRST_SLOW_MS", "1500");   // (as a real model: the first sentence after a load is several times slower)
    qputenv("QBAI_FAKE_SLOW_MS", "5");            // (50 ms of sound in 5 ms)
    QSignalSpy told(&session, &Session::readingMeasured), tested(&session, &Session::speedMeasured);
    {
        Page p;
        check(session.start(text, 0, s, &err), QStringLiteral("(a text is read)"), err);
        waitFor([&] { return session.generated() == 1; });
        check(speedNow() == 0, QStringLiteral("the first sentence says nothing"), QString::number(speedNow()));
        check(waitFor([] { return speedNow() > 0; }) && session.generated() <= 3, QStringLiteral("the second one gives the figure, while the text is read"));
        check(speedNow() < 0.6, QStringLiteral("... without the first one's slowness"), QString::number(speedNow()));
        check(measuredOn(kQwen, QStringLiteral("cpu")).size() > 0, QStringLiteral("... and says where the model ran"));
        check(p.speed().startsWith(QLatin1String("Faster than real time")) && told.count() >= 1 && tested.count() == 0, QStringLiteral("the page shows it at once"), p.speed());
        waitFor([&] { return session.state() == Session::Idle; }, 30000);
        check(!session.measuring() && idle(), QStringLiteral("no speed test is needed afterwards"));
    }
    // a figure of a reading makes up for the test that this reading ended
    forgetSpeed();
    session.measureSpeed(s, &err);
    session.start(text, 0, s, &err);
    check(session.testOwed(kQwen, QStringLiteral("cpu")), QStringLiteral("(Play ended a test)"));
    waitFor([] { return speedNow() > 0; });
    check(!session.testOwed(kQwen, QStringLiteral("cpu")), QStringLiteral("the reading has measured it: the test is not made up for"));
    session.stop();
    qunsetenv("QBAI_FAKE_FIRST_SLOW_MS");
    qunsetenv("QBAI_FAKE_SLOW_MS");
}

// ================================================================================================ German

static void inGerman()
{
    std::printf("---- the German program\n");
    waitFor(idle);
    qputenv("QB_LANGUAGE", "de");
    language::install();
    check(programLanguage() == QLatin1String("de") && language::active() == QLatin1String("de"), QStringLiteral("the German program tells its language"));
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    removePacks();
    forgetSpeed();
    setChoices(QString());
    server->held = {QStringLiteral("voices-de.zip")};
    Page p;
    check(waitFor([&] { return p.state() == QString::fromUtf8("Die Stimmen für Deutsch werden heruntergeladen. Vorlesen kann lesen, sobald sie da sind."); }),
          QStringLiteral("the page starts in German and says it in German"), p.state());
    check(p.speed() == QString::fromUtf8("Noch nicht gemessen: Die Stimmen fehlen.") && p.measure()->text() == QLatin1String("Messen"), QStringLiteral("... the speed line and its button, too"),
          p.speed() + QLatin1Char('|') + p.measure()->text());
    p.shot(QStringLiteral("german-coming"));
    server->release();
    check(waitFor([&] { return p.state().startsWith(QLatin1String("Bereit")) && stylePackInstalled(QStringLiteral("de")) && idle(); }), QStringLiteral("... and the German voices come"), p.state());
    p.shot(QStringLiteral("german-ready"));
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0114rTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0114rTest"));
    server = new Server;

    // the checks' catalog: one Qwen3-TTS model, the voices and styles of both languages, something else to download
    const QString work = home.path() + QStringLiteral("/work");
    QDir().mkpath(work);
    QJsonArray models;
    auto add = [&](const QString &id, const QString &kind, const QString &engine, const QStringList &langs, const QString &asset, const QString &name, const QByteArray &data) {
        server->files.insert(asset, data);
        models << QJsonObject{{"id", id}, {"title", id}, {"summary", "A model of the checks."}, {"kinds", QJsonArray{kind}}, {"engine", engine},
                              {"languages", QJsonArray::fromStringList(langs)}, {"license", "Apache-2.0"}, {"sizeMB", 1}, {"memoryMB", 50}, {"model", name},
                              {"files", QJsonArray{QJsonObject{{"name", name}, {"asset", asset}, {"size", double(data.size())}, {"sha256", sha(data)}}}}};
    };
    add(kQwen, QStringLiteral("tts"), QStringLiteral("qwen3-tts"), {QStringLiteral("en"), QStringLiteral("de")}, QStringLiteral("qwen.gguf"), QStringLiteral("talker.gguf"), QByteArray(4000, 'q'));
    add(QStringLiteral("t-other"), QStringLiteral("asr"), QStringLiteral("whisper"), {QStringLiteral("*")}, QStringLiteral("t-other.bin"), QStringLiteral("t.bin"), QByteArray(5000, 'o'));
    const QByteArray clip = wavFile(24000, 12000);
    for (const char *l : {"en", "de"}) {
        const QString lang = QLatin1String(l), voices = work + QStringLiteral("/voices-%1.zip").arg(lang), styles = work + QStringLiteral("/styles-%1.zip").arg(lang);
        {
            ZipWriter z(voices);
            z.addFile(QStringLiteral("voices.json"), QByteArrayLiteral("{\"format\":1}"));
            for (const QString &v : voiceIds())
                for (const QString &st : styleIds()) {
                    z.addFile(v + QLatin1Char('-') + st + QStringLiteral(".wav"), clip);
                    z.addFile(v + QLatin1Char('-') + st + QStringLiteral(".txt"), QByteArrayLiteral("The words."));
                }
            z.close();
            ZipWriter y(styles);
            y.addFile(QStringLiteral("styles.json"), QByteArrayLiteral("{\"format\":1,\"text\":\"The words.\"}"));
            for (const QString &v : voiceIds())
                y.addFile(v + QStringLiteral("-e3x3.wav"), clip);
            y.close();
        }
        for (const QString &kind : {QStringLiteral("voices"), QStringLiteral("styles")}) {
            QFile f(kind == QLatin1String("voices") ? voices : styles);
            (void)f.open(QIODevice::ReadOnly);
            add(kind + QLatin1Char('-') + lang, kind == QLatin1String("voices") ? QStringLiteral("voicepack") : QStringLiteral("stylepack"), QString(), {lang},
                kind + QLatin1Char('-') + lang + QStringLiteral(".zip"), QStringLiteral("read-aloud-%1-%2.zip").arg(kind, lang), f.readAll());
        }
    }
    writeFile(work + QStringLiteral("/catalog.json"), QJsonDocument(QJsonObject{{"format", 1}, {"release", "models-t"}, {"models", models}}).toJson());
    qputenv("QB_AI_CATALOG", (work + QStringLiteral("/catalog.json")).toUtf8());
    const QString fake = QStringLiteral(QB_TEST_BUILD_DIR) + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI "");
    qputenv("QB_AI_ENGINE_LIB", fake.toUtf8());

    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : home.path();
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    const qint64 GB = 1024LL * 1024 * 1024;
    sysmem::setFakeRam(sysmem::Figures{16 * GB, 12 * GB});
    server->listen(QHostAddress::LocalHost);
    const QByteArray base = QStringLiteral("http://127.0.0.1:%1/").arg(server->serverPort()).toUtf8();
    qputenv("QB_AI_MODEL_SOURCE", base);
    qputenv("QB_AI_ENGINE_SOURCE", base);
    typedef void (*OutScale)(double);
    if (auto scale = reinterpret_cast<OutScale>(QLibrary(fake).resolve("qbai_fake_out_set_scale")))
        scale(10);   // (the clock of the sound runs ten times faster)
    check(ai::Catalog::builtIn().models.size() == 6 && voicePackModel(QStringLiteral("en")) && voicePackModel(QStringLiteral("en"))->published(), QStringLiteral("(the catalog of the checks is read)"));

    readingFigures();
    firstLanguage();
    voices();
    speedLine();
    readingMeasures();
    inGerman();
    Session::shared().cancelMeasure();
    waitFor(idle);
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
