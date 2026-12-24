// Quillbinder Translation Server for Windows: the server's own parts, with stand-ins for the model, the key store and Windows Firewall
// (qb_translation_server_tests.exe <folder for pictures>; exit code = number of failed checks). The connection itself is tested by the
// suite v1100t of Quillbinder, against this very core.
//   - the server's key; Windows Firewall: what its rules mean for the server, the command that opens it, a no to Windows' question
//   - the start with Windows, also when it was switched off in Windows' settings
//   - the window: the three steps, the question about a new device, the symbol for off, on, working and a problem; in English and German
//   - the program itself: a second start, its end for an update, what the uninstaller takes away and what not
// With QB_TS_ENGINE=<qbai.dll> and QB_TS_MODEL=<a .gguf file> the real engine translates a sentence too (skipped without).
#include "AllowDialog.h"
#include "Autostart.h"
#include "EngineWorker.h"
#include "Firewall.h"
#include "ModelStore.h"
#include "ServerCore.h"
#include "ServerKeys.h"
#include "ServerWindow.h"

#include "core/collab/net/DeviceIdentity.h"
#include "core/translation/NamedKeyStore.h"
#include "core/translation/ServerLink.h"
#include "core/translation/Wire.h"
#include "tools/QbAi.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGroupBox>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>
#include <QStyleFactory>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>

#include <atomic>
#include <cstdio>
#include <functional>
#include <memory>
#include <thread>

using namespace qb;
using qb::translation::ServerLink;
using namespace qbts;

static int failures = 0;
static QString outDir;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(1500)));
    }
    std::fflush(stdout);
}
static bool waitFor(const std::function<bool()> &cond, int ms = 8000)
{
    QElapsedTimer t;
    t.start();
    while (!cond() && t.elapsed() < ms) {
        QEventLoop loop;
        QTimer::singleShot(5, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return cond();
}
static void settle(int ms) { waitFor([] { return false; }, ms); }

// ---------------------------------------------------------------- the stand-ins

class MemoryKeys : public crypto::KeyStore
{
public:
    explicit MemoryKeys(bool there = true) : m_there(there) {}
    QString name() const override { return QStringLiteral("memory"); }
    Status write(const QString &entry, const QByteArray &secret, QString *) override
    {
        if (!m_there || fails)
            return fails ? Status::Failed : Status::NoBackend;
        kept[entry] = secret;
        return Status::Ok;
    }
    Status read(const QString &entry, QByteArray *secret, QString *) override
    {
        if (!m_there || fails)
            return fails ? Status::Failed : Status::NoBackend;
        if (!kept.contains(entry))
            return Status::NotFound;
        *secret = kept.value(entry);
        return Status::Ok;
    }
    Status remove(const QString &entry, QString *) override
    {
        if (!m_there || fails)
            return fails ? Status::Failed : Status::NoBackend;
        return kept.remove(entry) ? Status::Ok : Status::NotFound;
    }
    bool fails = false;   // (a keyring that was never set up, or one that does not answer)
    QHash<QString, QByteArray> kept;

private:
    bool m_there;
};

// answers "<TEXT IN CAPITALS>" when the test lets it (or at once)
class FakeWorker : public Worker
{
public:
    State state() const override { return m_state; }
    QString modelTitle() const override { return QStringLiteral("Hy-MT3 7B (Tencent)"); }
    QString modelPrompt() const override { return QStringLiteral("hy-mt"); }
    void wake() override { ++wakes; }
    void rest() override { ++rests; }
    void ask(const Question &q) override
    {
        asked << q;
        if (atOnce)
            answerNow();
    }
    void answerNow()
    {
        const Question q = asked.last();
        QMetaObject::invokeMethod(
            this,
            [this, q] {
                if (q.stop->load())
                    return emit answered(q.key, {}, QStringLiteral("STOPPED"));
                QStringList l;
                for (int i = 0; i < qMax(1, q.choices); ++i)
                    l << QString::fromUtf8(q.text).toUpper() + (i ? QString::number(i) : QString());
                emit answered(q.key, l, QString());
            },
            Qt::QueuedConnection);
    }
    void setState(State s)
    {
        m_state = s;
        emit stateChanged();
    }
    QList<Question> asked;
    bool atOnce = true;
    int wakes = 0, rests = 0;

private:
    State m_state = State::Ready;
};

struct Device {
    QTemporaryDir dir;
    MemoryKeys keys;
    std::unique_ptr<ServerLink> link;
    QString reason;
    int waits = 0, finished = 0, paired = 0;
    explicit Device(const QString &name = QStringLiteral("Tablet"))
    {
        ServerLink::Config c;
        c.dir = dir.path();
        c.keys = &keys;
        c.deviceName = name;
        c.discovery = false;
        c.pingMs = 300;
        c.silentMs = 1500;
        link = std::make_unique<ServerLink>(c);
        QObject::connect(link.get(), &ServerLink::pairingWaits, [this] { ++waits; });
        QObject::connect(link.get(), &ServerLink::pairingFinished, [this](bool ok, const QString &r) { ++finished, paired += ok, reason = r; });
    }
};

// one question from a thread of its own, as the Translation Helper asks
struct Ask {
    std::atomic_bool done{false}, cancel{false};
    int status = -99;
    QStringList answers;
    QString error;
    std::thread thread;
    Ask(ServerLink *link, const QString &text, int choices = 0, bool loadOnly = false)
    {
        const qbai_api *api = link->table();
        thread = std::thread([this, api, text, choices, loadOnly] {
            qbai_load_params lp{};
            lp.size = int(sizeof lp);
            qbai_model *m = api->load(&lp);
            if (!m) {
                error = QString::fromUtf8(api->last_error());
                status = QBAI_ERROR;
                done = true;
                return;
            }
            if (loadOnly) {
                status = QBAI_OK;
            } else {
                const QByteArray t = text.toUtf8();
                qbai_answer_params p{};
                p.size = int(sizeof p);
                p.text = t.constData();
                p.choices = choices;
                p.user = this;
                p.cancel = [](void *u) { return static_cast<Ask *>(u)->cancel ? 1 : 0; };
                p.answer = [](int, const char *a, void *u) { static_cast<Ask *>(u)->answers << QString::fromUtf8(a); };
                status = api->answer(m, &p);
                if (status != QBAI_OK)
                    error = QString::fromUtf8(api->last_error());
            }
            api->unload(m);
            done = true;
        });
    }
    bool wait(int ms = 8000)
    {
        return waitFor([this] { return done.load(); }, ms);
    }
    ~Ask()
    {
        cancel = true;
        waitFor([this] { return done.load(); }, 10000);
        thread.join();
    }
};

static void shot(QWidget *w, const QString &name)
{
    settle(120);
    QStringList cut;
    for (const QLabel *l : w->findChildren<QLabel *>())
        if (l->isVisible() && l->wordWrap() && l->height() < l->heightForWidth(l->width()))
            cut << l->text();
    check(cut.isEmpty(), name + QStringLiteral(": every text is whole"), cut.join(QLatin1Char('\n')));
    w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png"));
}

// ---------------------------------------------------------------- the server's own parts

static void testKeys()
{
    std::printf("\n-- the server's key\n");
    QTemporaryDir dir;
    MemoryKeys none(false), some;
    ServerKeys a(dir.path(), some);
    QByteArray got;
    check(a.write(QStringLiteral("k"), "secret") == crypto::KeyStore::Status::Ok && some.kept.value(QStringLiteral("k")) == "secret"
              && QDir(dir.path()).isEmpty(),
          QStringLiteral("the key is in the system's key store, in no file"));
    ServerKeys b(dir.path(), none);
    check(b.read(QStringLiteral("k"), &got) == crypto::KeyStore::Status::NotFound, QStringLiteral("no key store: no key yet"));
    // (in %LOCALAPPDATA%, which Windows shows to this user alone)
    check(b.write(QStringLiteral("k"), "secret") == crypto::KeyStore::Status::Ok && b.read(QStringLiteral("k"), &got) == crypto::KeyStore::Status::Ok && got == "secret",
          QStringLiteral("it is kept in a file then"));
    check(ServerKeys(dir.path(), some).read(QStringLiteral("k"), &got) == crypto::KeyStore::Status::Ok && got == "secret", QStringLiteral("and is used on, also when a key store is there later"));

    // a key store that is there and fails (found with the packed program, 2026-12-24)
    QTemporaryDir fresh, used;
    MemoryKeys broken;
    broken.fails = true;
    ServerKeys c(fresh.path(), broken);
    QString why;
    qb::translation::NamedKeyStore named(c, QStringLiteral("k"));
    const auto first = qb::collab::net::DeviceIdentity::loadOrCreate(fresh.path(), named, &why);
    check(first && QFileInfo::exists(fresh.path() + QStringLiteral("/server.key")), QStringLiteral("a key store that fails at the first start: the key is in the file, the server starts"), why);
    const auto again = qb::collab::net::DeviceIdentity::loadOrCreate(fresh.path(), named, &why);
    check(first && again && first->pin() == again->pin(), QStringLiteral("... and has the same key at the next start"));
    MemoryKeys sometimes;
    ServerKeys d(used.path(), sometimes);
    qb::translation::NamedKeyStore other(d, QStringLiteral("k"));
    const auto kept = qb::collab::net::DeviceIdentity::loadOrCreate(used.path(), other, &why);
    sometimes.fails = true;
    check(kept && !qb::collab::net::DeviceIdentity::loadOrCreate(used.path(), other, &why) && !QFileInfo::exists(used.path() + QStringLiteral("/server.key")),
          QStringLiteral("a server that has its key in the store gets no other one because the store does not answer once"));
    sometimes.fails = false;
    const auto back = qb::collab::net::DeviceIdentity::loadOrCreate(used.path(), other, &why);
    check(kept && back && kept->pin() == back->pin(), QStringLiteral("... and has it again when it answers"));
}

// ---------------------------------------------------------------- Windows Firewall

static const int kDomain = 1, kPrivate = 2, kPublic = 4, kAll = 0x7fffffff;

static QString program() { return QDir::toNativeSeparators(QCoreApplication::applicationFilePath()); }

// a rule for this program: "50574"; "": every port
static Firewall::Rule ours(const char *ports, bool allow = true, int protocol = 6, int profiles = kAll)
{
    Firewall::Rule r;
    r.program = program();
    r.ports = QString::fromLatin1(ports);
    r.allow = allow;
    r.protocol = protocol;
    r.profiles = profiles;
    return r;
}

static Firewall::Report report(int profiles, const QList<Firewall::Rule> &rules, bool on = true, bool blocksAll = false)
{
    Firewall::Report r;
    r.read = true;
    for (int bit : {kDomain, kPrivate, kPublic})
        if (profiles & bit)
            r.profiles << Firewall::Report::Profile{bit, on, blocksAll, false};
    r.rules = rules;
    return r;
}

static void testRules()
{
    std::printf("\n-- what the rules of Windows Firewall mean\n");
    using S = Firewall::State;
    const auto state = [](const Firewall::Report &r) { return Firewall::judge(r, program(), 50574); };
    const auto says = [&](const Firewall::Report &r, S wanted, const char *what) {
        const S got = state(r);
        check(got == wanted, QString::fromLatin1(what), QStringLiteral("state %1").arg(int(got)));
    };
    says(Firewall::Report(), S::Unknown, "no answer from Windows: not known");
    says(report(kPrivate, {}, false), S::None, "Windows Firewall is off");
    says(report(kPrivate, {}), S::Closed, "no rule: closed");
    says(report(kPrivate, {ours("50574")}), S::Open, "the rule that this program makes: open");
    says(report(kPrivate, {ours("60000")}), S::Closed, "a rule for an earlier port: closed");
    says(report(kPrivate, {ours("80, 50000-51000")}), S::Open, "a range of ports with this one in it: open");
    says(report(kPrivate, {ours("", true, 256)}), S::Open, "every port for this program: open");
    says(report(kPrivate, {ours("50574", true, 17)}), S::Closed, "UDP alone: closed");
    // Windows' own question at a program's first start makes these
    says(report(kPrivate, {ours("*", true, 6, kPrivate)}), S::Open, "yes to Windows' own question, in a private network: open");
    says(report(kPublic, {ours("*", true, 6, kPrivate)}), S::Closed, "the same rule in a public network: closed");
    says(report(kPrivate | kPublic, {ours("*", true, 6, kPrivate)}), S::Closed, "in both at once (Wi-Fi and a VPN): one of them is closed");
    says(report(kPrivate, {ours("50574"), ours("*", false)}), S::Closed, "no to Windows' own question blocks, whatever else is allowed");
    says(report(kPrivate, {ours("50574")}, true, true), S::Closed, "Windows' \"block all incoming connections\": closed");
    Firewall::Rule other = ours("50574");
    other.program = QStringLiteral("C:\\Program Files\\Other\\other.exe");
    says(report(kPrivate, {other}), S::Closed, "a rule for another program: closed");
    other.program.clear();
    says(report(kPrivate, {other}), S::Open, "a rule for this port and every program: open");
    other.ports.clear();
    says(report(kPrivate, {other}), S::Closed, "a rule without a program and a port (the apps' own) is not taken for ours");
    Firewall::Rule app = ours("50574");
    app.limited = true;
    says(report(kPrivate, {app}), S::Closed, "nor one for a service or an app");
    Firewall::Rule off = ours("50574");
    off.enabled = false;
    says(report(kPrivate, {off}), S::Closed, "nor one that is switched off");
    Firewall::Rule spelled = ours("50574");
    spelled.program = QDir::fromNativeSeparators(spelled.program).toUpper();
    says(report(kPrivate, {spelled}), S::Open, "the program's path in another spelling is the same program");
}

static void testFirewall()
{
    using S = Firewall::State;
    std::printf("\n-- opening the firewall\n");
    std::atomic_bool open{false};
    std::atomic_int answer{-1};
    QString ran;
    Firewall f;
    f.setSystemForTest([&] { return report(kPublic, open ? QList<Firewall::Rule>{ours("50574")} : QList<Firewall::Rule>{ours("*", false)}); },
                       [&](const QString &command) {
                           ran = command;
                           open = answer == 0;
                           return answer.load();
                       });
    int ended = 0;
    bool ok = false;
    QString why;
    QObject::connect(&f, &Firewall::opened, &f, [&](bool o, const QString &d) { ++ended, ok = o, why = d; });
    f.refresh(50574);
    check(waitFor([&] { return f.state() == Firewall::State::Closed; }) && !f.name().isEmpty(), QStringLiteral("closed"));
    f.open(50574);
    check(waitFor([&] { return ended == 1; }) && !ok && why.isEmpty(), QStringLiteral("a no to Windows' question is no fault to report"), why);
    answer = 1;
    f.open(50574);
    check(waitFor([&] { return ended == 2; }) && !ok && !why.isEmpty(), QStringLiteral("a rule that Windows does not take is one"));
    answer = 0;
    f.open(50574);
    check(waitFor([&] { return ended == 3 && f.state() == Firewall::State::Open; }) && ok, QStringLiteral("opened, and asked again"));
    std::printf("      %s\n", qPrintable(ran));
    check(ran.indexOf(QLatin1String("delete rule")) >= 0 && ran.indexOf(QLatin1String("delete rule")) < ran.indexOf(QLatin1String("add rule")),
          QStringLiteral("a rule that blocks this program goes first"), ran);
    check(ran.contains(QLatin1String("protocol=TCP localport=50574")) && ran.contains(QLatin1String("protocol=UDP localport=5353")) && ran.count(QLatin1String("add rule")) == 2,
          QStringLiteral("two rules: this port, and being found"), ran);
    check(ran.count(QStringLiteral("program=\"%1\"").arg(program())) == 3 && ran.count(QLatin1String("remoteip=10.0.0.0/8,172.16.0.0/12,192.168.0.0/16")) == 2,
          QStringLiteral("for this program alone, from private addresses only"), ran);
    check(!ran.contains(QLatin1String("allprofiles")) && !ran.contains(QLatin1String("state off")), QStringLiteral("the firewall itself is not touched"));
    // two questions at once: the later one counts
    f.refresh(50574);
    f.refresh(60000);
    check(waitFor([&] { return f.state() == Firewall::State::Closed; }), QStringLiteral("another port, asked while the first answer was on its way: closed for that one"));

    Firewall real;
    real.refresh(50574);
    check(waitFor([&] { return real.state() != Firewall::State::Unknown; }, 30000), QStringLiteral("Windows itself answers"));
    std::printf("      Windows Firewall now: %s\n", real.state() == Firewall::State::None ? "off" : real.state() == Firewall::State::Open ? "open" : "closed");
    // the real rule, on a machine that is thrown away and lets this program change it without a question (GitHub's)
    if (!qEnvironmentVariableIsSet("QB_TS_FIREWALL")) {
        std::printf("SKIP  the real rule (QB_TS_FIREWALL)\n");
        return;
    }
    const auto becomes = [&](S wanted) {
        real.refresh(50574);
        QElapsedTimer t;
        t.start();
        int answers = 0;
        const auto c = QObject::connect(&real, &Firewall::changed, &real, [&] { ++answers; });
        const bool right = waitFor([&] { return answers > 0; }, 30000) && real.state() == wanted;
        QObject::disconnect(c);
        std::printf("      state %d after %lld ms\n", int(real.state()), static_cast<long long>(t.elapsed()));
        return right;
    };
    check(becomes(S::Closed), QStringLiteral("Windows Firewall is on and has no rule for this program"));
    check(real.openAndWait(50574) && becomes(S::Open), QStringLiteral("the command makes a rule that is read as open"));
    check(real.closeAndWait() && becomes(S::Closed), QStringLiteral("and the other one takes it out again"));
}

// ---------------------------------------------------------------- the start with Windows

static void testAutostart()
{
    std::printf("\n-- the start with Windows\n");
    const QString place = QStringLiteral("HKEY_CURRENT_USER\\Software\\Quillbinder server tests %1").arg(QCoreApplication::applicationPid());
    autostart::setPlaceForTest(place);
    const QString name = QStringLiteral("Quillbinder Translation Server");
    const auto entry = [&] { return QSettings(place + QStringLiteral("\\Run"), QSettings::NativeFormat).value(name).toString(); };
    check(!autostart::isOn(), QStringLiteral("off at first"));
    QString why;
    check(autostart::set(true, &why) && autostart::isOn(), QStringLiteral("switched on"), why);
    check(entry() == QStringLiteral("\"%1\" --background").arg(program()), QStringLiteral("the entry starts this program without its window"), entry());
    {
        QSettings s(place + QStringLiteral("\\Explorer\\StartupApproved\\Run"), QSettings::NativeFormat);
        s.setValue(name, QString(QChar(3)) + QString(5, QChar(0)));
    }
    check(!autostart::isOn(), QStringLiteral("switched off in Windows' settings: the box shows it"));
    check(autostart::set(true) && autostart::isOn(), QStringLiteral("and switches it on again"));
    {
        QSettings s(place + QStringLiteral("\\Run"), QSettings::NativeFormat);
        s.setValue(name, QStringLiteral("\"C:\\old\\server.exe\" --background"));
    }
    autostart::refresh();
    check(entry() == autostart::command(), QStringLiteral("a program that was moved corrects its entry"), entry());
    check(autostart::set(false) && !autostart::isOn() && entry().isEmpty(), QStringLiteral("switched off again"));
    autostart::refresh();
    check(!autostart::isOn(), QStringLiteral("and it stays off"));
}

// ---------------------------------------------------------------- the window

static void testWindow(bool german)
{
    std::printf("\n-- the window%s\n", german ? " (German)" : "");
    QTemporaryDir dir;
    MemoryKeys keys;
    ServerCore::Config c;
    c.dir = dir.path();
    c.keys = &keys;
    c.name = QStringLiteral("Tower");
    c.discovery = false;
    EngineWorker real(qEnvironmentVariable("QB_TS_ENGINE", QStringLiteral(QB_TEST_ENGINE)));
    FakeWorker fake;
    ServerCore core(c, &fake);
    tp::ModelStore store;
    store.setDataDir(dir.path());
    std::atomic_int opened{0};   // (the port that the command opened; the server's own is another one in every run)
    Firewall fire;
    fire.setSystemForTest([&] { return report(kPrivate, opened ? QList<Firewall::Rule>{ours(QByteArray::number(opened.load()).constData())} : QList<Firewall::Rule>()); },
                          [&](const QString &command) {
                              opened = QRegularExpression(QStringLiteral("protocol=TCP localport=(\\d+)")).match(command).captured(1).toInt();
                              return 0;
                          });
    QSettings settings(dir.path() + QStringLiteral("/settings.ini"), QSettings::IniFormat);
    const QString lang = german ? QStringLiteral("-de") : QString();
    ServerWindow w(&core, &real, &store, &fire, &settings);
    w.show();
    check(w.screen()->availableGeometry().contains(w.frameGeometry()), QStringLiteral("the whole window fits on the screen, above the taskbar"),
          QStringLiteral("%1 x %2 at %3, %4").arg(w.frameGeometry().width()).arg(w.frameGeometry().height()).arg(w.frameGeometry().x()).arg(w.frameGeometry().y()));
    check(waitFor([&] { return real.areDevicesKnown(); }, 30000), QStringLiteral("the engine lists this computer's devices"));
    check(w.status() == Status::Off, QStringLiteral("a new server is off until it is turned on"));
    check(waitFor([&] { return fire.state() == Firewall::State::Closed; }), QStringLiteral("(the firewall has answered)"));
    shot(&w, QStringLiteral("server-1-off") + lang);
    auto *on = w.findChild<QPushButton *>(QStringLiteral("turnOnOff"));
    on->click();
    check(core.isOn() && w.status() == Status::Setup && settings.value(QStringLiteral("on")).toBool(), QStringLiteral("Turn On; the model is missing"));
    shot(&w, QStringLiteral("server-2-setup") + lang);
    auto *model = w.findChild<QComboBox *>(QStringLiteral("model"));
    check(model->count() == 2 && model->itemData(0).toString() == QLatin1String("hy-mt3-7b"), QStringLiteral("the two models that translate, the better one first"), QString::number(model->count()));
    auto *openIt = w.findChild<QPushButton *>(QStringLiteral("openFirewall"));
    auto *fireBox = w.findChild<QGroupBox *>(QStringLiteral("stepFirewall"));
    check(openIt->isVisible() && !fireBox->title().contains(QChar(0x2713)), QStringLiteral("the closed firewall is an open step"));
    openIt->click();
    check(waitFor([&] { return !openIt->isVisible() && fireBox->title().contains(QChar(0x2713)); }), QStringLiteral("the button opens it: the step is done"), fireBox->title());

    // a new device
    Device d;
    QString atFirst;   // the window's line under "On" at the moment the first device is there
    QFile noModel(dir.path() + QStringLiteral("/no-model.gguf"));
    noModel.open(QIODevice::WriteOnly);
    real.setModel({QStringLiteral("hy-mt3-7b"), QStringLiteral("Hy-MT3 7B"), QStringLiteral("hy-mt"), noModel.fileName()});
    const QString before = w.findChild<QLabel *>(QStringLiteral("statusLine"))->text();
    QObject::connect(&core, &ServerCore::devicesChanged, &w, [&] {
        if (atFirst.isEmpty() && !core.devices().isEmpty())
            atFirst = w.findChild<QLabel *>(QStringLiteral("statusLine"))->text();
    });
    AllowDialog *question = nullptr;
    for (QWidget *q : QApplication::topLevelWidgets())
        if (auto *a = qobject_cast<AllowDialog *>(q))
            question = a;
    check(question && !question->isVisible(), QStringLiteral("(the question's window waits)"));
    w.hide();
    d.link->pair(QStringLiteral("127.0.0.1"), core.port());
    check(waitFor([&] { return question->isVisible(); }) && question->textLabel()->text().contains(QLatin1String("Tablet")) && question->textLabel()->text().contains(QLatin1String("127.0.0.1")),
          QStringLiteral("a device asks: the question comes up, with the server's window closed too"), question->textLabel()->text());
    // (what a writer types goes to the part of the question that has the keyboard)
    const auto type = [question] {
        for (const int key : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space})
            for (const QEvent::Type t : {QEvent::KeyPress, QEvent::KeyRelease}) {
                QKeyEvent e(t, key, Qt::NoModifier, key == Qt::Key_Space ? QStringLiteral(" ") : QStringLiteral("\r"));
                QApplication::sendEvent(question->focusWidget() ? question->focusWidget() : question, &e);
            }
    };
    check(!question->allowButton()->isEnabled() && !question->refuseButton()->isEnabled(), QStringLiteral("a click that was meant for something else answers nothing"));
    type();
    waitFor([&] { return question->allowButton()->isEnabled(); }, 3000);
    type();
    settle(100);
    check(question->isVisible() && question->allowButton()->isEnabled() && core.devices().isEmpty(), QStringLiteral("Enter and the space bar answer nothing either"));
    shot(question, QStringLiteral("server-3-question") + lang);
    question->allowButton()->click();
    check(waitFor([&] { return d.paired == 1; }) && !question->isVisible(), QStringLiteral("Allow lets it in"));
    w.show();
    settle(100);
    shot(&w, QStringLiteral("server-4-allowed") + lang);
    check(!atFirst.isEmpty() && atFirst != before, QStringLiteral("the line under \"On\" asks no longer for a device"), before + QStringLiteral(" / ") + atFirst);
    real.setModel({});
    auto *list = w.findChild<QListWidget *>(QStringLiteral("devices"));
    check(waitFor([&] { return list->count() == 1 && list->item(0)->text().startsWith(QLatin1String("Tablet")); }), QStringLiteral("the device is in the list"));
    // closing the question is no yes, and it goes with its device
    {
        Device e(QStringLiteral("Phone"));
        e.link->pair(QStringLiteral("127.0.0.1"), core.port());
        waitFor([&] { return question->isVisible(); });
        question->close();
        check(waitFor([&] { return e.finished == 1; }) && !e.paired && core.devices().size() == 1, QStringLiteral("closing the question lets nobody in"));
        e.link->pair(QStringLiteral("127.0.0.1"), core.port());
        waitFor([&] { return question->isVisible() && e.waits == 2; });
        e.link->cancelPairing();
        check(waitFor([&] { return !question->isVisible(); }) && core.devices().size() == 1, QStringLiteral("the question goes when the device takes it back"));
    }
    // the symbol while it works. (The window looks at the real worker for the model's state; it has none here, so the step stays
    // open: the working state is checked at the picture.)
    const QImage off = statusIcon(Status::Off).pixmap(22, 22).toImage(), ready = statusIcon(Status::On).pixmap(22, 22).toImage(),
                 work = statusIcon(Status::Working).pixmap(22, 22).toImage(), work2 = statusIcon(Status::Working, 1).pixmap(22, 22).toImage(),
                 bad = statusIcon(Status::Problem).pixmap(22, 22).toImage();
    check(off != ready && ready != work && work != work2 && bad != work && bad != ready, QStringLiteral("off, on, working (two pictures) and a problem differ in the symbol"));
    QImage row(5 * 72, 72, QImage::Format_ARGB32_Premultiplied);
    row.fill(QColor(60, 60, 60));
    {
        QPainter p(&row);
        int x = 4;
        for (const QIcon &i : {statusIcon(Status::Off), statusIcon(Status::Setup), statusIcon(Status::On), statusIcon(Status::Working), statusIcon(Status::Problem)}) {
            p.drawPixmap(x, 4, i.pixmap(64, 64));
            x += 72;
        }
    }
    row.save(outDir + QStringLiteral("/server-6-symbols.png"));
    on->click();
    check(!core.isOn() && w.status() == Status::Off && !settings.value(QStringLiteral("on")).toBool(), QStringLiteral("Turn Off; kept for the next start"));
    check(waitFor([&] { return !d.link->isConnected(); }, 3000), QStringLiteral("the device's connection has ended"));
    // an engine that is not there: the window says so instead of staying silent
    {
        EngineWorker none(QStringLiteral("C:/nowhere/qbai.dll"));
        ServerCore::Config c2 = c;
        QTemporaryDir other;
        c2.dir = other.path();
        ServerCore core2(c2, &none);
        ServerWindow w2(&core2, &none, &store, &fire, &settings);
        w2.turn(true);
        check(waitFor([&] { return w2.status() == Status::Problem; }), QStringLiteral("an engine that is missing is a problem that the window shows"));
        check(!w2.findChild<QLabel *>(QStringLiteral("modelText"))->text().contains(QLatin1String("Hugging")), QStringLiteral("and step 1 says why"),
              w2.findChild<QLabel *>(QStringLiteral("modelText"))->text());
        w2.turn(false);
    }
    // without a symbol in the taskbar the window does not vanish
    w.tray()->hide();
    w.close();
    check(w.isVisible() && w.isMinimized(), QStringLiteral("no symbol in the taskbar: closing makes the window small, the server does not vanish"));
    // ... but Quit ends it (found with the packed program: Qt asks the window, which said no)
    w.showNormal();
    QTimer late;
    late.setSingleShot(true);
    QObject::connect(&late, &QTimer::timeout, [] { QCoreApplication::exit(7); });
    late.start(3000);
    QTimer::singleShot(0, w.findChild<QPushButton *>(QStringLiteral("quit")), &QPushButton::click);
    check(QApplication::exec() == 0, QStringLiteral("Quit ends the program, also without a symbol in the taskbar"));
}

// ---------------------------------------------------------------- the program

struct Started {
    QProcess p;
    explicit Started(const QStringList &arguments) { p.start(QStringLiteral(QB_TEST_SERVER_EXE), arguments); }
    ~Started()
    {
        if (p.state() != QProcess::NotRunning) {
            p.kill();
            p.waitForFinished(5000);
        }
    }
    bool ends(int ms = 40000)
    {
        return waitFor([this] { return p.state() == QProcess::NotRunning; }, ms);
    }
};

static bool answers(quint16 port)
{
    QTcpSocket s;
    s.connectToHost(QHostAddress(QHostAddress::LocalHost), port);
    return s.waitForConnected(500);
}

static void testProgram()
{
    std::printf("\n-- the program itself\n");
    if (!QFile::exists(QStringLiteral(QB_TEST_SERVER_EXE))) {
        check(false, QStringLiteral("the program is built"), QStringLiteral(QB_TEST_SERVER_EXE));
        return;
    }
    QTemporaryDir place;
    const QString dir = place.path() + QStringLiteral("/Übersetzung für mich");
    QDir().mkpath(dir);
    quint16 port = 0;
    {
        QTcpServer free;
        free.listen(QHostAddress::LocalHost);
        port = free.serverPort();
        QSettings s(dir + QStringLiteral("/settings.ini"), QSettings::IniFormat);
        s.setValue(QStringLiteral("port"), port);
    }
    const QStringList data{QStringLiteral("--data"), dir}, quit = data + QStringList{QStringLiteral("--quit")};
    {
        Started none(quit);
        check(none.ends() && none.p.exitCode() == 0, QStringLiteral("no server runs: \"end it\" is done at once"));
    }
    {
        Started server(data + QStringList{QStringLiteral("--background")});
        check(waitFor([&] { return answers(port); }, 30000), QStringLiteral("the server starts and is there for its devices"));
        Started again(data);
        check(again.ends() && again.p.exitCode() == 0 && server.p.state() == QProcess::Running, QStringLiteral("a second start only shows the window of the first"));
        Started end(quit);
        check(end.ends() && end.p.exitCode() == 0, QStringLiteral("it is told to end (an update)"), QString::number(end.p.exitCode()));
        check(server.p.waitForFinished(100) || server.p.state() == QProcess::NotRunning, QStringLiteral("and its process is gone when the other one says so"));
        check(server.p.exitStatus() == QProcess::NormalExit && server.p.exitCode() == 0, QStringLiteral("in good order"), QString::number(server.p.exitCode()));
    }
    QFile mine(dir + QStringLiteral("/my own.txt"));
    mine.open(QIODevice::WriteOnly);
    mine.write("x");
    mine.close();
    check(QFile::exists(dir + QStringLiteral("/device.json")), QStringLiteral("its folder holds what it needs for the next start"));
    {
        Started server(data + QStringList{QStringLiteral("--background")});
        waitFor([&] { return answers(port); }, 30000);
        Started away(data + QStringList{QStringLiteral("--remove-settings")});
        check(away.ends() && away.p.exitCode() == 0 && server.ends(1000), QStringLiteral("the uninstaller ends it too"), QString::number(away.p.exitCode()));
    }
    check(QDir(dir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot) == QStringList{QStringLiteral("my own.txt")}, QStringLiteral("takes all its files away, and nothing that is not its own"),
          QDir(dir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).join(QStringLiteral(", ")));
}

// ---------------------------------------------------------------- the real engine

static void testReal()
{
    const QString lib = qEnvironmentVariable("QB_TS_ENGINE"), file = qEnvironmentVariable("QB_TS_MODEL");
    if (lib.isEmpty() || file.isEmpty()) {
        std::printf("\nSKIP  the real engine (QB_TS_ENGINE, QB_TS_MODEL)\n");
        return;
    }
    std::printf("\n-- the real engine\n");
    QTemporaryDir dir;
    MemoryKeys keys;
    ServerCore::Config c;
    c.dir = dir.path();
    c.keys = &keys;
    c.name = QStringLiteral("Tower");
    c.discovery = false;
    EngineWorker worker(lib);
    ServerCore core(c, &worker);
    check(waitFor([&] { return worker.areDevicesKnown(); }, 30000) && !worker.devices().isEmpty(), QStringLiteral("the engine lists this computer's devices"));
    for (const ai::Device &d : worker.devices())
        std::printf("      %s\n", qPrintable(d.name));
    worker.setModel({QStringLiteral("hy-mt3-7b"), QStringLiteral("Hy-MT3 7B (Tencent)"), QStringLiteral("hy-mt"), file});
    core.turnOn();
    Device d;
    QObject::connect(&core, &ServerCore::deviceAsks, &core, [&] { core.answerDevice(true); });
    d.link->pair(QStringLiteral("127.0.0.1"), core.port());
    check(waitFor([&] { return d.paired == 1; }), QStringLiteral("(paired)"));
    QElapsedTimer t;
    t.start();
    Ask a(d.link.get(), QStringLiteral("Translate the following segment into English, without additional explanation.\n\nWie kann es dir so egal sein?"));
    check(a.wait(400000) && a.status == QBAI_OK && !a.answers.value(0).trimmed().isEmpty(), QStringLiteral("a real translation comes back"), a.error);
    std::printf("      %s   (%lld ms with loading, on %s)\n", qPrintable(a.answers.value(0)), static_cast<long long>(t.elapsed()), qPrintable(worker.deviceName()));
    worker.rest();
    check(waitFor([&] { return worker.state() == Worker::State::Resting; }), QStringLiteral("the model can be put to rest"));
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("QB_DATA_DIR", (home.path() + QStringLiteral("/data")).toUtf8());
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_TEST_TS_LOOPBACK", "1");
    const QByteArray place = "HKEY_CURRENT_USER\\Software\\Quillbinder server tests program";
    qputenv("QB_TEST_TS_STARTLIST", place);   // (the program that is started here: not Windows' real list)
    QApplication app(argc, argv);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QApplication::setQuitOnLastWindowClosed(false);
    qRegisterMetaType<qbts::Question>();
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::tempPath() + QStringLiteral("/shots");
    QDir().mkpath(outDir);
    testKeys();
    testRules();
    testFirewall();
    testAutostart();
    testWindow(false);
    {
        QTranslator t, h, q;
        const bool ok = q.load(QStringLiteral(":/server/translations/qt_de.qm")) && h.load(QStringLiteral(":/server/translations/tp_de.qm"))
                        && t.load(QStringLiteral(":/server/translations/server_de.qm"));
        check(ok, QStringLiteral("the German texts are in the program"));
        for (QTranslator *x : {&q, &h, &t})
            app.installTranslator(x);
        testWindow(true);
        for (QTranslator *x : {&q, &h, &t})
            app.removeTranslator(x);
    }
    testProgram();
    testReal();
    for (const QString &key : {QStringLiteral("HKEY_CURRENT_USER\\Software\\Quillbinder server tests %1").arg(QCoreApplication::applicationPid()), QString::fromLatin1(place)})
        QSettings(key, QSettings::NativeFormat).remove(QString());
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
