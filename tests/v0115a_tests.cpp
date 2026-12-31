// 0.115.0: the login of a sync server that asks for one (user name and password), and the settings page without the choice of the project's own
// public server and without its Legal Notice:
//   - the login's key: the same as the server's install script works out (tests/sync_server_tests.py checks the script against the same value)
//   - a device that had chosen the public server up to 0.114 still uses it, now as an address in the field
//   - the page: the address, the two fields, what is said when something is missing, what is kept and where (never the password)
//   - a server code with a login in it, and the address line without one
//   - a project's own server with a login (the window behind "Sync Server..." in the inspector)
//   - an invitation's code carries the host's login; a device with a login of its own keeps it
//   - through a test relay (engines/qbwan/testrelay) that knows one login's key: the right password is let in, a wrong one and none are not
//   - by hand, against a server set up with packaging/server/install-relay.sh:
//       QB_SYNC_SERVER_LOGIN='qbserver1~<host>~<fingerprint>~-|<user>|<password>' xvfb-run -a ./qb_v0115a_tests
//
//   xvfb-run -a ./qb_v0115a_tests /tmp/shots
#include "core/WanEngine.h"
#include "core/collab/JoinCode.h"
#include "core/collab/Service.h"
#include "core/collab/WanNode.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/TlsLink.h"
#include "core/crypto/KeyStore.h"
#include "tools/QbWan.h"
#include "ui/AppSettings.h"
#include "ui/JoinLinks.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/LiveSyncPage.h"
#include "ui/LiveSyncServiceControl.h"
#include "ui/LiveSyncTab.h"
#include "ui/SecretPlace.h"
#include "ui/Theme.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTranslator>
#include <QUrl>
#include <cstdio>

using namespace qb;
using namespace qb::collab;
using namespace qb::livesync;

static int failures = 0;
static QString shots;
static int timeFactor = 1;

// PBKDF2, HMAC-SHA-256, 600000 rounds, 32 bytes; the salt: the first 8 bytes of SHA-256("quillbinder-login-1:anna")
static const QString kPassword = QStringLiteral("the weir at dusk");
static const QString kKey = QStringLiteral("bdc360a1e95ee7b192a1013f078cc04a9af3c07cd2b8c0e8a6d1d758be750ecb");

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

static bool waitFor(const std::function<bool()> &done, int ms = 20000)
{
    return QTest::qWaitFor(done, ms * timeFactor);
}

static void shot(QWidget *w, const QString &name)
{
    if (shots.isEmpty() || !w)
        return;
    QDir().mkpath(shots);
    for (int i = 0; i < 3; ++i)
        QApplication::sendPostedEvents(), QApplication::processEvents(); // (a line that has grown moves what is below it)
    w->grab().save(shots + QLatin1Char('/') + name + QLatin1String(".png"));
}

// every setting as text (in the file itself a map is written in a form that hides its words)
static QString allSettings()
{
    QSettings s;
    s.sync();
    QString all;
    for (const QString &k : s.allKeys())
        QDebug(&all) << k << s.value(k);
    return all;
}

struct Page {
    LiveSyncPage page;
    QLineEdit *address, *user, *password;
    QLabel *state;
    Page()
    {
        page.resize(640, 900);
        page.show();
        QTest::qWait(50);
        address = page.findChild<QLineEdit *>(QStringLiteral("liveSyncWanServer"));
        user = page.findChild<QLineEdit *>(QStringLiteral("liveSyncWanUser"));
        password = page.findChild<QLineEdit *>(QStringLiteral("liveSyncWanPassword"));
        state = page.findChild<QLabel *>(QStringLiteral("liveSyncWanState"));
    }
    bool whole() const { return address && user && password && state; }
    static void type(QLineEdit *e, const QString &text) // as a writer does: into the field, the old text replaced, Enter
    {
        e->setFocus();
        e->selectAll();
        if (text.isEmpty())
            QTest::keyClick(e, Qt::Key_Delete);
        else
            QTest::keyClicks(e, text);
        QTest::keyClick(e, Qt::Key_Return);
        e->clearFocus();
    }
};

// ---------------------------------------------------------------- 1. the key

static void theKey()
{
    std::printf("== the login's key\n");
    check(wanLoginKey(QStringLiteral("anna"), kPassword) == kKey, QStringLiteral("the key of a name and a password is the one the server's install script works out"),
          wanLoginKey(QStringLiteral("anna"), kPassword));
    check(wanLoginKey(QStringLiteral(" Anna "), kPassword) == kKey, QStringLiteral("... a capital letter or a space around the name makes no difference"));
    check(wanLoginKey(QStringLiteral("anna"), kPassword + QLatin1Char(' ')) != kKey, QStringLiteral("... every sign of the password counts"));
    check(wanLoginKey(QString(), kPassword).isEmpty() && wanLoginKey(QStringLiteral("anna"), QString()).isEmpty(), QStringLiteral("... no key without a name or a password"));
    check(cleanLoginName(QStringLiteral("Ben.Miller_2")) == QLatin1String("ben.miller_2") && cleanLoginName(QStringLiteral("ben miller")).isEmpty()
              && cleanLoginName(QStringLiteral(".ben")).isEmpty() && cleanLoginName(QString(33, QLatin1Char('a'))).isEmpty() && cleanLoginName(QStringLiteral("b\u00f6rn")).isEmpty(),
          QStringLiteral("a user name: letters from a to z, digits, and . _ -, up to 32"));
    WanServer s;
    check(parseServerCode(QStringLiteral("qbserver1~sync.example.org~-~") + kKey, &s) && s.secret == kKey, QStringLiteral("a server code can hold a login's key (so 0.114 and older can use such a server, too)"));
}

// ---------------------------------------------------------------- 2. the choice of the public server is gone

static void theOldChoice()
{
    std::printf("== a device that had chosen the project's public server\n");
    {
        QSettings s;
        s.setValue(QStringLiteral("livesync/wanOfficial"), true);
        s.setValue(QStringLiteral("livesync/wanServer"), QStringLiteral("own.example.org"));
        s.sync();
    }
    check(prefWanServer() == QLatin1String("quillbinder.net") && programWanServer().host == QLatin1String("quillbinder.net") && programWanServer().pin.isEmpty()
              && programWanServerToConnect().secret.isEmpty(),
          QStringLiteral("it still uses quillbinder.net, without a login"), prefWanServer());
    FakeLiveSyncControl fake;
    setLiveSyncControl(&fake);
    fake.on = fake.wanOn = fake.wan.on = true;
    fake.wan.server = QStringLiteral("quillbinder.net");
    fake.wan.relay = QBWAN_OK;
    {
        Page p;
        check(p.whole() && p.address->text() == QLatin1String("quillbinder.net") && p.address->isEnabled(), QStringLiteral("the page shows its address in the field, where it can be changed"),
              p.whole() ? p.address->text() : QString());
        QStringList words;
        for (const QAbstractButton *b : p.page.findChildren<QAbstractButton *>())
            words << b->text() << b->toolTip();
        for (const QLabel *l : p.page.findChildren<QLabel *>())
            words << l->text() << l->toolTip();
        const QString all = words.join(QLatin1Char('\n'));
        check(p.page.findChildren<QRadioButton *>().isEmpty() && !all.contains(QLatin1String("official"), Qt::CaseInsensitive) && !all.contains(QLatin1String("Legal Notice"))
                  && !all.contains(QLatin1String("quillbinder.net - ")) && !QFile::exists(QStringLiteral(":/legal/connecting-server-notice.en.md")),
              QStringLiteral("no choice of an official server and no Legal Notice, on the page or in the program"));
        Page::type(p.address, QStringLiteral("sync.example.org"));
        QSettings s;
        s.sync();
        check(prefWanServer() == QLatin1String("sync.example.org") && !s.contains(QStringLiteral("livesync/wanOfficial")) && fake.calls.contains(QStringLiteral("wansettings")),
              QStringLiteral("another address typed in: it is used, and the old choice is gone"), prefWanServer());
        Page::type(p.address, QString());
        check(prefWanServer().isEmpty() && !programWanServer().isSet(), QStringLiteral("the address taken out: no server"), prefWanServer());
    }
    setLiveSyncControl(nullptr);
}

// ---------------------------------------------------------------- 3. the page

static void thePage()
{
    std::printf("== the page: the login\n");
    FakeLiveSyncControl fake;
    setLiveSyncControl(&fake);
    fake.on = fake.wanOn = fake.wan.on = true;
    fake.wan.relay = QBWAN_RELAY_NO_SECRET;
    const QString host = QStringLiteral("sync.example.org");
    {
        Page p;
        if (!p.whole()) {
            check(false, QStringLiteral("(the fields)"));
            setLiveSyncControl(nullptr);
            return;
        }
        Page::type(p.address, host);
        fake.wan.server = host;
        emit fake.wanChanged();
        check(p.page.serverCheck() == QLatin1String("refused") && p.state->text().contains(QLatin1String("asks for a user name and a password")),
              QStringLiteral("a server that asks for a login: the line says so, and it does not turn into \"does not answer\""), p.page.serverCheck() + QLatin1String(" | ") + p.state->text());
        shot(&p.page, QStringLiteral("1-asks"));
        Page::type(p.user, QStringLiteral("Anna"));
        check(p.state->text().contains(QLatin1String("Type the password")) && p.user->text() == QLatin1String("Anna") && wanSecret(host).isEmpty(),
              QStringLiteral("a name without a password: the line asks for it, the name stays"), p.state->text());
        emit fake.wanChanged(); // (the server's state can change at any time)
        check(p.user->text() == QLatin1String("Anna"), QStringLiteral("... also when the server's state changes meanwhile"), p.user->text());
        fake.calls.clear();
        p.password->setFocus();
        QTest::keyClicks(p.password, kPassword);
        check(p.password->echoMode() == QLineEdit::Password && p.password->displayText() != kPassword, QStringLiteral("the password is not shown"));
        QTest::keyClick(p.password, Qt::Key_Return);
        p.password->clearFocus();
        emit p.password->editingFinished(); // (in a window that is not the active one, leaving the field says nothing)
        check(p.state->text().contains(QLatin1String("Setting up the login")) && p.page.isVisible(), QStringLiteral("the key is worked out while the page goes on"), p.state->text());
        check(waitFor([&] { return wanSecret(host) == kKey; }) && prefWanUser(host) == QLatin1String("anna"), QStringLiteral("the login is kept: the name in the settings, its key in the key store"),
              wanSecret(host));
        waitFor([&] { return p.password->text().isEmpty(); }, 2000);
        check(p.password->text().isEmpty() && p.password->placeholderText() == QLatin1String("kept") && p.user->text() == QLatin1String("anna"),
              QStringLiteral("... the password's field is empty again and says \"kept\""), p.password->placeholderText());
        check(fake.calls.count(QStringLiteral("wansettings")) == 1 && p.page.serverCheck() != QLatin1String("no answer") && programWanServerToConnect().secret == kKey,
              QStringLiteral("... the program connects anew with it, once"), fake.calls.join(QLatin1Char(' ')));
        const QString all = allSettings();
        check(all.contains(QLatin1String("anna")) && !all.contains(kPassword) && !all.contains(kKey), QStringLiteral("neither the password nor the key is in the settings"), all.left(2000));
        check(secretplace::knownEntries().contains(wanSecretEntry(host)), QStringLiteral("the key moves along when the place for passwords and keys changes"));
        fake.wan.relay = QBWAN_RELAY_DENIED;
        emit fake.wanChanged();
        check(p.state->text().contains(QLatin1String("refused the login")), QStringLiteral("a login the server does not know: the line says so"), p.state->text());
        fake.wan.relay = QBWAN_OK;
        emit fake.wanChanged();
        check(p.state->text().contains(QLatin1String("Online at the sync server")), QStringLiteral("a login it knows: online"), p.state->text());
        shot(&p.page, QStringLiteral("2-online"));
        // another server has another login; the first one's stays
        Page::type(p.address, QStringLiteral("other.example.org"));
        check(p.user->text().isEmpty() && p.password->placeholderText().isEmpty(), QStringLiteral("another address: its login is empty"), p.user->text());
        Page::type(p.address, host);
        check(p.user->text() == QLatin1String("anna") && p.password->placeholderText() == QLatin1String("kept") && wanSecret(host) == kKey, QStringLiteral("... back again: the first one is still kept"));
        // what cannot be a login
        Page::type(p.user, QStringLiteral("anna miller"));
        check(p.state->text().contains(QLatin1String("not a user name")) && prefWanUser(host) == QLatin1String("anna"), QStringLiteral("a name with a space: the line says what a name can be, the login stays"), p.state->text());
        Page::type(p.user, QStringLiteral("anna"));
        check(p.state->text().contains(QLatin1String("Online")), QStringLiteral("... the kept name again: all is as before"), p.state->text());
        // the name taken out: the login goes
        Page::type(p.user, QString());
        check(prefWanUser(host).isEmpty() && wanSecret(host).isEmpty() && p.password->placeholderText().isEmpty(), QStringLiteral("the name taken out: the login is forgotten, its key too"));
        // the login first, the address after it
        Page::type(p.address, QString());
        Page::type(p.user, QStringLiteral("anna"));
        Page::type(p.password, kPassword);
        check(prefWanUser(host).isEmpty() && p.password->text() == kPassword, QStringLiteral("a login typed before the address waits for it"));
        Page::type(p.address, host);
        check(waitFor([&] { return wanSecret(host) == kKey; }), QStringLiteral("... and is kept with the address"));
        waitFor([&] { return p.password->text().isEmpty(); }, 2000);
        forgetWanLogin(host);
    }
    {
        // the options closed at once: the login is kept all the same
        auto p = std::make_unique<Page>();
        Page::type(p->user, QStringLiteral("anna"));
        Page::type(p->password, kPassword);
        p.reset();
        check(waitFor([&] { return wanSecret(host) == kKey; }) && prefWanUser(host) == QLatin1String("anna"), QStringLiteral("the options closed right after typing: the login is kept all the same"));
        Page q;
        check(q.user->text() == QLatin1String("anna") && q.password->text().isEmpty() && q.password->placeholderText() == QLatin1String("kept"), QStringLiteral("the page opened again shows the name, never the password"));
    }
    {
        // server codes, by the button and pasted into the field
        Page p;
        const QString pin(64, QLatin1Char('b')), code = QStringLiteral("qbserver1~sync.example.org~%1~").arg(pin);
        Page::type(p.address, code + QLatin1Char('-'));
        check(p.address->text() == host && prefWanPin(host) == pin && wanSecret(host) == kKey && prefWanUser(host) == QLatin1String("anna"),
              QStringLiteral("the server's address line (a code without a login) pasted into the field: the fingerprint is kept, the login stays"), p.address->text());
        dialogHooks().inputText = [&](QWidget *, const QString &, const QString &) { return code + QStringLiteral("0123456789abcdef0123456789abcdef"); };
        p.page.findChild<QPushButton *>(QStringLiteral("liveSyncWanCode"))->click();
        dialogHooks().inputText = nullptr;
        check(wanSecret(host) == QLatin1String("0123456789abcdef0123456789abcdef") && prefWanUser(host).isEmpty() && p.user->text().isEmpty() && p.password->placeholderText().isEmpty(),
              QStringLiteral("a whole server code: its login takes the place of the typed one"));
        Page::type(p.address, QStringLiteral("qbserver1~nonsense"));
        check(p.state->text().contains(QLatin1String("not a server code")) && prefWanServer() == host, QStringLiteral("a code that is none is refused with a sentence, the server stays"), p.state->text());
    }
    // Live Sync off: nothing can be typed
    fake.on = false;
    {
        Page p;
        check(!p.address->isEnabled() && !p.user->isEnabled() && !p.password->isEnabled(), QStringLiteral("Live Sync off: the three fields are off"));
    }
    forgetWanLogin(host);
    setPrefWanPin(host, QString());
    setPrefWanServer(QString());
    setLiveSyncControl(nullptr);
}

// ---------------------------------------------------------------- 4. a project's own server

static void theProjectsServer()
{
    std::printf("== a project's own server\n");
    const QString host = QStringLiteral("project.example.org");
    SyncServerDialog d;
    d.show();
    auto *address = d.findChild<QLineEdit *>(QStringLiteral("syncServerAddress"));
    auto *user = d.findChild<QLineEdit *>(QStringLiteral("syncServerUser"));
    auto *password = d.findChild<QLineEdit *>(QStringLiteral("syncServerPassword"));
    auto *note = d.findChild<QLabel *>(QStringLiteral("syncServerNote"));
    d.accept();
    check(d.isVisible() && note->isVisible() && note->text().contains(QLatin1String("server's address")), QStringLiteral("no address: the window says so and stays"), note->text());
    address->setText(QStringLiteral("https://Project.example.org/"));
    user->setText(QStringLiteral("Anna"));
    d.accept();
    check(d.isVisible() && note->text().contains(QLatin1String("password")), QStringLiteral("a name without a password: the same"), note->text());
    QTest::keyClicks(password, kPassword);
    check(!note->isVisible(), QStringLiteral("... and the line goes as soon as the password is typed"));
    shot(&d, QStringLiteral("3-project-server"));
    d.accept();
    check(waitFor([&] { return !d.isVisible(); }) && d.result() == QDialog::Accepted && d.server().host == host && d.server().secret == kKey && d.user() == QLatin1String("anna"),
          QStringLiteral("address, name and password: the server with its login"), d.server().host + QLatin1Char(' ') + d.server().secret);
    SyncServerDialog e;
    e.show();
    e.findChild<QLineEdit *>(QStringLiteral("syncServerAddress"))->setText(QStringLiteral("qbserver1~project.example.org~-~0123456789abcdef0123456789abcdef"));
    e.accept();
    check(!e.isVisible() && e.server().host == host && e.server().secret == QLatin1String("0123456789abcdef0123456789abcdef") && e.user().isEmpty(), QStringLiteral("a server code in the same field does as well"));
}

// ---------------------------------------------------------------- 5. an invitation's code

static void theInvitation(const QString &tmp)
{
    std::printf("== an invitation carries the host's login\n");
    auto id = net::DeviceIdentity::createEphemeral(QStringLiteral("Guest"));
    Service::Config cfg;
    cfg.dir = tmp + QStringLiteral("/guest");
    cfg.identity = id.get();
    cfg.deviceName = QStringLiteral("Guest");
    cfg.address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.discovery = false;
    cfg.localSocket = false;
    Service svc(cfg);
    QString err;
    check(svc.start(&err), QStringLiteral("(a device's Live Sync runs)"), err);
    ServiceControl control(&svc);
    const QString host = QStringLiteral("sync.example.org"), hosts = QStringLiteral("a-login-key-of-the-hosts-user-000");
    JoinCode code;
    code.server.host = host;
    code.server.secret = hosts;
    code.endpoint = QString(64, QLatin1Char('c'));
    code.secret = QByteArray(32, 's');
    code.uuid = QStringLiteral("11111111-2222-4333-8444-555555555555");
    // the device has only the address of the same server
    setPrefWanServer(host);
    control.joinWithCode(code.text());
    check(wanSecret(host) == hosts && prefWanUser(host).isEmpty(), QStringLiteral("a device that has only the server's address gets the login along with the code"), wanSecret(host));
    svc.cancelCodeJoin();
    // the device has a login of its own
    keepWanLogin(host, QStringLiteral("ben"), QString(64, QLatin1Char('b')));
    control.joinWithCode(code.text());
    check(wanSecret(host) == QString(64, QLatin1Char('b')) && prefWanUser(host) == QLatin1String("ben"), QStringLiteral("a device with a login of its own keeps it"), wanSecret(host));
    svc.cancelCodeJoin();
    setPrefWanServer(QStringLiteral("other.example.org")); // (the code's server becomes the project's own)
    control.joinWithCode(code.text());
    check(wanSecret(host) == QString(64, QLatin1Char('b')), QStringLiteral("... also when its own server is another one"), wanSecret(host));
    svc.cancelCodeJoin();
    // a device without any
    forgetWanLogin(host);
    control.joinWithCode(code.text());
    check(wanSecret(host) == hosts, QStringLiteral("a device without a login for that server gets the code's"), wanSecret(host));
    svc.cancelCodeJoin();
    svc.stop();
    forgetWanLogin(host);
    setPrefWanServer(QString());
    setPrefWanOn(false);
}

// ---------------------------------------------------------------- 6. through a relay

static void throughARelay(const QString &tmp)
{
    std::printf("== a test relay that knows one login\n");
    QString bin = qEnvironmentVariable("QB_WAN_TESTRELAY");
    if (bin.isEmpty())
        bin = QStringLiteral(QB_TEST_QBWAN_DIR "/bin/qbwan-testrelay.exe");
    QProcess relay;
    relay.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    relay.start(bin, {QStringLiteral("--secret"), kKey});
    const bool answers = relay.waitForStarted(10000) && waitFor([&] { relay.waitForReadyRead(50); return relay.canReadLine(); });
    const QJsonObject o = QJsonDocument::fromJson(answers ? relay.readLine() : QByteArray()).object();
    check(answers && !o.isEmpty(), QStringLiteral("(the test relay runs: tools/build-qbwan.sh with QB_QBWAN_TESTRELAY=1)"), relay.errorString());
    if (!answers)
        return;
    WanServer s;
    const QUrl url(o.value(QStringLiteral("url")).toString());
    s.host = url.host();
    s.port = url.port();
    s.pin = o.value(QStringLiteral("pin")).toString();
    s.quicPort = o.value(QStringLiteral("quic_port")).toInt();
    auto id = net::DeviceIdentity::createEphemeral(QStringLiteral("Desk"));
    Service::Config cfg;
    cfg.dir = tmp + QStringLiteral("/desk");
    cfg.identity = id.get();
    cfg.deviceName = QStringLiteral("Desk");
    cfg.address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.discovery = false;
    cfg.localSocket = false;
    Service svc(cfg);
    QString err;
    svc.start(&err);
    Service::WanConfig c;
    c.on = true;
    c.key = QByteArray(32, '\0');
    wan::Engine::instance().api()->new_secret_key(reinterpret_cast<uint8_t *>(c.key.data()));
    const auto with = [&](const QString &secret, int want) {
        c.server = s;
        c.server.secret = secret;
        svc.setWan(c, &err);
        return waitFor([&] { return svc.wanState().relay == want; });
    };
    check(with(QString(), QBWAN_RELAY_NO_SECRET), QStringLiteral("without a login: turned away, and the program knows that a login is missing"), QString::number(svc.wanState().relay));
    check(with(wanLoginKey(QStringLiteral("anna"), QStringLiteral("the weir at dawn")), QBWAN_RELAY_DENIED), QStringLiteral("with a wrong password: refused"), QString::number(svc.wanState().relay));
    check(with(wanLoginKey(QStringLiteral("anna"), kPassword), QBWAN_OK), QStringLiteral("with the right one: online"), QString::number(svc.wanState().relay));
    svc.stop();
    relay.kill();
    relay.waitForFinished(5000);
}

// ---------------------------------------------------------------- 7. by hand: a server set up with the install script

static void aRealServer(const QString &tmp, const QString &given)
{
    std::printf("== a server set up with the install script\n");
    const QStringList parts = given.split(QLatin1Char('|'));
    if (parts.size() != 3) {
        check(false, QStringLiteral("QB_SYNC_SERVER_LOGIN: <address line>|<user>|<password>"));
        return;
    }
    auto id = net::DeviceIdentity::createEphemeral(QStringLiteral("Laptop"));
    Service::Config cfg;
    cfg.dir = tmp + QStringLiteral("/laptop");
    cfg.identity = id.get();
    cfg.deviceName = QStringLiteral("Laptop");
    cfg.address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.discovery = false;
    cfg.localSocket = false;
    Service svc(cfg);
    QString err;
    check(svc.start(&err), QStringLiteral("(Live Sync runs)"), err);
    ServiceControl control(&svc);
    setLiveSyncControl(&control);
    setPrefEnabled(true);
    joinlink::setAnswer(joinlink::Answer::No);
    {
        Page p;
        Page::type(p.address, parts.at(0));
        control.setWanEnabled(true);
        check(waitFor([&] { return p.state->text().contains(QLatin1String("asks for a user name and a password")); }, 40000), QStringLiteral("the address alone: the server asks for a login"), p.state->text());
        QTest::qWait(25000); // (longer than the check of a server that was just chosen)
        check(p.state->text().contains(QLatin1String("asks for a user name and a password")), QStringLiteral("... the line still says so after 25 seconds"), p.state->text());
        Page::type(p.user, parts.at(1));
        Page::type(p.password, QStringLiteral("not the password"));
        check(waitFor([&] { return p.state->text().contains(QLatin1String("refused the login")); }, 40000), QStringLiteral("a wrong password: refused"), p.state->text());
        shot(&p.page, QStringLiteral("4-real-refused"));
        Page::type(p.password, parts.at(2));
        check(waitFor([&] { return p.state->text().contains(QLatin1String("Online at the sync server")); }, 40000), QStringLiteral("the right one: online"), p.state->text());
        shot(&p.page, QStringLiteral("5-real-online"));
    }
    control.setWanEnabled(false);
    setLiveSyncControl(nullptr);
    svc.stop();
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + QLatin1String("/run")).toUtf8());
    QDir().mkpath(home.path() + QLatin1String("/run"));
    QFile::setPermissions(home.path() + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_SKIP_FIRST_START", "1");
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_LS_STRICT", "0");
    qputenv("QB_LS_SWITCH_ON", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0115aTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0115aTest"));
    QApplication app(argc, argv);
    if (argc > 1)
        shots = QString::fromLocal8Bit(argv[1]);
    timeFactor = qBound(1, qEnvironmentVariableIntValue("QB_ST_TIME_FACTOR"), 10);
    AppSettings::instance().load();
    theme::apply();
    QTemporaryDir tmp;

    qputenv("QB_WAN_LIB", QB_TEST_QBWAN_DIR "/lib/" QBWAN_LIBRARY_WINDOWS);
    QString err;
    const bool tls = net::DeviceIdentity::available() && net::TlsLink::available();
    if (const QString given = qEnvironmentVariable("QB_SYNC_SERVER_LOGIN"); !given.isEmpty()) {
        aRealServer(tmp.path(), given);
        std::printf("\n%d failure(s)\n", failures);
        return failures;
    }
    theKey();
    theOldChoice();
    thePage();
    theProjectsServer();
    if (!tls) {
        check(true, QStringLiteral("(this build has no Botan TLS: the service checks are skipped)"));
    } else {
        theInvitation(tmp.path());
        const bool loaded = wan::Engine::instance().ensureLoaded(&err);
        check(loaded, QStringLiteral("libqbwan loads (%1)").arg(wan::libraryPath()), err);
        if (loaded)
            throughARelay(tmp.path());
    }
    {
        // the page in German, for the eye
        QTranslator de;
        if (de.load(QStringLiteral(":/translations/quillbinder_de.qm"))) {
            QCoreApplication::installTranslator(&de);
            FakeLiveSyncControl fake;
            setLiveSyncControl(&fake);
            fake.on = fake.wanOn = fake.wan.on = true;
            fake.wan.server = QStringLiteral("sync.example.org");
            fake.wan.relay = QBWAN_RELAY_NO_SECRET;
            setPrefWanServer(fake.wan.server);
            Page p;
            check(p.state->text().contains(QLatin1String("Benutzernamen")), QStringLiteral("the page in German"), p.state->text());
            shot(&p.page, QStringLiteral("6-german"));
            SyncServerDialog d;
            d.show();
            QTest::qWait(50);
            shot(&d, QStringLiteral("7-german-project-server"));
            setLiveSyncControl(nullptr);
            QCoreApplication::removeTranslator(&de);
        } else {
            check(false, QStringLiteral("(the German texts load)"));
        }
    }
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
