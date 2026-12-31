// 0.112.0: the token, a lock of the server's encrypted projects on a small ESP32 board. The token is its real program, the Arduino sketch, built
// for this computer (token_board/). Checks:
//   wire    what the two say to each other: the token learns nothing, and nobody else gets anything out of it
//   box     the lock in the file: each token opens it alone, another one does not
//   setup   the token's own Wi-Fi and its page: which Wi-Fis there are, a wrong password, another name, switched off after it; set up again; all new
//   board   the token's program: the button, pairing, another address, a power cut, strangers, two boards, made new, no Wi-Fi
//   locks   the real server and a device: a token is paired and set up on the page; it goes and comes back; the server starts again; a
//           spare token; all three locks; an old token is taken off
//   xvfb-run -a ./qb_v0112t_tests /tmp/shots        (QB_V0112T_PART=<wire|box|setup|board|locks>[,...] runs those parts)
#include "nas_locks_fixture.h"
#include "Token.h"

#include "core/third_party/monocypher/monocypher.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageAuthenticationCode>
#include <QNetworkDatagram>
#include <QRandomGenerator>
#include <QSet>
#include <QUdpSocket>

namespace {
void writeAll(const QString &path, const QByteArray &bytes)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size())
        std::printf("FAIL cannot write %s\n", qPrintable(path)), ++failures;
}
const uint8_t *u(const QByteArray &b) { return reinterpret_cast<const uint8_t *>(b.constData()); }
uint8_t *u(QByteArray &b) { return reinterpret_cast<uint8_t *>(b.data()); }

quint16 freeUdpPort()
{
    QUdpSocket s;
    s.bind(QHostAddress::AnyIPv4, 0);
    return s.localPort();
}

// the token's program, on an address of this computer
struct Board {
    QString dir, address, log;
    quint16 port;
    double speed;
    std::unique_ptr<QProcess> proc;
    // it knows its Wi-Fi already; fresh: it does not, and opens its own
    Board(const QString &folder, quint16 p, const QString &at, double s = 1, bool fresh = false) : dir(folder), address(at), port(p), speed(s)
    {
        if (!fresh && !QFileInfo::exists(wifiFile())) {
            QByteArray wifi(33 + 65, '\0');
            wifi.replace(0, 4, "Home").replace(33, 13, "home password");
            QDir().mkpath(dir + QStringLiteral("/qbtoken"));
            writeAll(wifiFile(), wifi);
        }
        on(fresh ? "Its own Wi-Fi is open" : "It is in the Wi-Fi. Its address:");
    }
    ~Board() { off(); }
    QString wifiFile() const { return dir + QStringLiteral("/qbtoken/wifi"); }
    void on(const char *until = "It is in the Wi-Fi. Its address:")
    {
        proc = std::make_unique<QProcess>();
        proc->setProcessChannelMode(QProcess::MergedChannels);
        // (QB_TOKEN_BOARD_BY_HAND: another program with the same arguments, the bridge to the board maker's emulator: docs/dev-notes/test-suites.md)
        proc->start(qEnvironmentVariable("QB_TOKEN_BOARD_BY_HAND", QStringLiteral(QB_TOKEN_BOARD)), {dir, address, QString::number(port), QString::number(speed)});
        const qsizetype before = log.size(); // (it was on before: what it said then does not count)
        waitFor([&] { return read(), log.indexOf(QLatin1String(until), before) >= 0; });
    }
    void off()
    {
        if (proc) {
            read();
            proc->kill();
            proc->waitForFinished(3000);
        }
        proc.reset();
    }
    void read()
    {
        if (proc)
            log += QString::fromUtf8(proc->readAll());
    }
    bool says(const char *text)
    {
        read();
        return log.contains(QLatin1String(text));
    }
    void tell(const char *command)
    {
        proc->write(QByteArray(command) + '\n');
        proc->waitForBytesWritten(1000);
    }
    void press()
    {
        const qsizetype before = (read(), log.size());
        tell("press");
        waitFor([&] { return read(), log.indexOf(QLatin1String("The button was pressed"), before) >= 0; });
    }
    // the light now, and how often it changed since the last question
    std::pair<bool, int> light()
    {
        const qsizetype before = (read(), log.size());
        tell("light");
        static const QRegularExpression re(QStringLiteral("light (on|off) (\\d+)"));
        QRegularExpressionMatch m;
        waitFor([&] { return read(), (m = re.match(log, before)).hasMatch(); });
        return {m.captured(1) == QLatin1String("on"), m.captured(2).toInt()};
    }
    QString name()
    {
        static const QRegularExpression re(QStringLiteral("Token ([0-9A-F]{2}-[0-9A-F]{2}): It starts"));
        return re.match(log).captured(1);
    }
    QByteArray secret() const { return readAll(dir + QStringLiteral("/qbtoken/secret")); }
};

TokenLink::Config linkTo(quint16 port)
{
    TokenLink::Config c;
    c.tokenPort = port;
    c.ownPort = 0;
    c.onlyLoopback = true;
    c.againMs = 100;
    c.askMs = 1000;
    c.pairMs = 1500;
    c.othersMs = 300;
    return c;
}

struct Asker {
    TokenLink link;
    QList<Token> paired;
    QHash<QByteArray, QByteArray> got;
    QStringList from;
    int rounds = 0;
    explicit Asker(const TokenLink::Config &c) : link(c)
    {
        QObject::connect(&link, &TokenLink::paired, &link, [this](const Token &t) { paired << t; });
        QObject::connect(&link, &TokenLink::answered, &link, [this](int, const QByteArray &id, const QByteArray &shared, const QString &address) {
            got.insert(id, QByteArray(shared.constData(), shared.size()));
            from << address;
        });
        QObject::connect(&link, &TokenLink::asked, &link, [this](int) { ++rounds; });
    }
    TokenLink::Pairing pair(const QString &address = QString(), const std::function<void()> &meanwhile = {})
    {
        link.pair(QByteArray(16, 's'), address);
        if (meanwhile)
            meanwhile();
        waitFor([&] { return link.pairing() != TokenLink::Pairing::Looking; });
        return link.pairing();
    }
    // what comes of asking these tokens about these locks
    QHash<QByteArray, QByteArray> ask(const QList<TokenLink::Ask> &l)
    {
        got.clear();
        const int before = rounds;
        link.ask(1, l);
        waitFor([&] { return rounds > before; });
        return got;
    }
};

// sends a packet to a board, and what comes back within a moment
QByteArray sendRaw(const QByteArray &packet, const Board &b, int ms = 250)
{
    QUdpSocket s;
    s.bind(QHostAddress::LocalHost, 0);
    s.writeDatagram(packet, QHostAddress(b.address), b.port);
    waitFor([&] { return s.hasPendingDatagrams(); }, ms);
    return s.hasPendingDatagrams() ? s.receiveDatagram().data() : QByteArray();
}
} // namespace

static void testWire()
{
    std::printf("== what the server and the token say to each other\n");
    using namespace tokenwire;
    // a token by hand, as its program computes
    QByteArray s = randomBytes(32), pub(32, 0);
    crypto_x25519_public_key(u(pub), u(s));
    const auto times = [&](const QByteArray &point) {
        QByteArray y(32, 0);
        crypto_x25519(u(y), u(s), u(point));
        return y;
    };
    const auto mac = [](const QByteArray &key, const QByteArray &text) { return QMessageAuthenticationCode::hash(text, key, QCryptographicHash::Sha256); };
    const Hello h = Hello::make("0123456789abcdef");
    const QByteArray hello = h.packet();
    check(hello.size() == 96 && hello.startsWith(QByteArray("QBTK\x01\x01", 6)) && !hello.contains(h.secret), QStringLiteral("HELLO has its form, and not the server's secret"));
    const QByteArray auth = mac(times(hello.mid(38, 32)), "Quillbinder token 1 pair" + hello.mid(6, 64) + pub);
    QByteArray here = QByteArray("QBTK\x01\x02", 6) + h.nonce + pub;
    here += mac(auth, here);
    const Token t = tokenOf(h, here);
    check(t.isValid() && t.publicKey == pub && t.auth == auth && t.name().size() == 5, QStringLiteral("both sides compute the same key"), t.name());
    QByteArray bent = here;
    bent[30] = char(bent[30] ^ 1);
    check(!tokenOf(h, bent).isValid() && !tokenOf(Hello::make("0123456789abcdef"), here).isValid() && !tokenOf(h, here.left(80)).isValid(), QStringLiteral("a changed answer, or one to another question, is none"));

    const tokenwire::Lock lock = newLock(t);
    check(lock.shared.size() == 32 && lock.shared != newLock(t).shared && times(lock.point) == lock.shared, QStringLiteral("a lock is made without asking the token, another one each time"));
    int right = 0;
    QSet<QByteArray> seen;
    bool leaks = false;
    for (int i = 0; i < 200; ++i) {
        const Question q = ask(t, lock.point);
        const QByteArray x = q.packet.mid(30, 32), y = times(x);
        QByteArray give = QByteArray("QBTK\x01\x06", 6) + t.id() + q.nonce + y;
        give += mac(auth, give);
        right += sharedOf(t, q, give) == lock.shared;
        seen << x << y;
        leaks = leaks || x == lock.point || y == lock.shared || q.packet.contains(q.blind);
        if (i == 0) {
            QByteArray other = give;
            other[40] = char(other[40] ^ 4);
            check(sharedOf(t, q, other).isEmpty() && sharedOf(t, ask(t, lock.point), give).isEmpty(), QStringLiteral("a changed answer, or an old one played again, brings nothing"));
            QByteArray wrong = QByteArray("QBTK\x01\x06", 6) + t.id() + q.nonce + randomBytes(32);
            wrong += mac(auth, wrong);
            check(sharedOf(t, q, wrong) != lock.shared, QStringLiteral("a token with the right key and another secret number does not bring what opens the lock"));
        }
    }
    check(right == 200, QStringLiteral("each of 200 questions brings the lock's key back"), QString::number(right));
    check(seen.size() == 400 && !leaks, QStringLiteral("... and no two of them, nor of the answers, look alike; none shows the key"));
    // The test vector of RFC 7748, 6.1: the board's library (libsodium) and the server's (Monocypher) mean the same by "times"
    s = QByteArray::fromHex("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
    check(times(QByteArray::fromHex("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f")).toHex() == "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742",
          QStringLiteral("the curve is that of RFC 7748"));
}

static void testBox(const QString &tmp)
{
    std::printf("== the lock in the file\n");
    if (!crypto::available()) {
        check(true, QStringLiteral("(this build has no encryption)"));
        return;
    }
    using namespace tokenwire;
    QString err;
    const auto token = [](QByteArray *secret) {
        *secret = randomBytes(32);
        Token t;
        t.publicKey = QByteArray(32, 0);
        crypto_x25519_public_key(u(t.publicKey), u(*secret));
        t.auth = randomBytes(32);
        t.address = QStringLiteral("192.168.1.50");
        return t;
    };
    QByteArray s1, s2, s3;
    const Token t1 = token(&s1), t2 = token(&s2), t3 = token(&s3);
    LockBox::Secrets secrets;
    secrets.deviceKey = "the device key of the server";
    secrets.passphrase = "the passphrase of the server's key";
    LockBox::Choice c = choiceOf(false, {});
    c.tokens = {t1, t2};
    LockBox box(tmp + QStringLiteral("/locks.json"));
    QHash<QString, QByteArray> shares;
    check(box.make(c, secrets, &shares, &err) && shares.size() == 1 && box.kinds() == QStringList{QStringLiteral("token")}, QStringLiteral("a lock with two tokens is made"), err);
    LockBox again(box.path());
    check(again.load() == LockBox::State::Ok && again.tokens().size() == 2 && again.tokens().at(0).token.publicKey == t1.publicKey && again.tokens().at(1).token.auth == t2.auth
              && again.tokens().at(0).token.address == t1.address,
          QStringLiteral("it is read again as it was written"));
    const auto brings = [&](const QByteArray &secret, const QByteArray &point) {
        QByteArray k(32, 0);
        crypto_x25519(u(k), u(secret), u(point));
        return k;
    };
    const QByteArray share1 = again.shareOfToken(t1.id(), brings(s1, again.tokens().at(0).point)), share2 = again.shareOfToken(t2.id(), brings(s2, again.tokens().at(1).point));
    check(!share1.isEmpty() && share1 == share2 && share1 == shares.value(QStringLiteral("token")), QStringLiteral("each of the two brings the lock's share alone"));
    check(again.open({{QStringLiteral("token"), share1}}) && again.open({{QStringLiteral("token"), share1}})->passphrase == secrets.passphrase, QStringLiteral("... and it opens"));
    check(again.shareOfToken(t1.id(), brings(s2, again.tokens().at(0).point)).isEmpty() && again.shareOfToken(t3.id(), brings(s3, again.tokens().at(0).point)).isEmpty() && again.shareOfToken(t1.id(), {}).isEmpty(),
          QStringLiteral("another token brings nothing"));
    const QByteArray raw = readAll(box.path());
    check(!raw.contains(share1.toBase64()) && !raw.contains(brings(s1, again.tokens().at(0).point).toBase64()) && !raw.contains(secrets.passphrase.toBase64()), QStringLiteral("the file has neither the share nor what opens it"));

    c = choiceOf(true, LockBox::secretOfKeyFile(LockBox::newKeyFile()));
    c.tokens = {t2};
    const QList<TokenLink::Ask> old = again.tokens();
    check(again.make(c, secrets, &shares, &err) && shares.size() == 3, QStringLiteral("all three locks, and the first token is taken off"), err);
    check(again.shareOfToken(t1.id(), brings(s1, old.at(0).point)).isEmpty() && again.shareOfToken(t2.id(), brings(s2, old.at(1).point)).isEmpty() && !again.shareOfToken(t2.id(), brings(s2, again.tokens().at(0).point)).isEmpty(),
          QStringLiteral("the old one opens nothing any more; the other one has a new lock"));
    auto two = shares;
    two.remove(QStringLiteral("token"));
    check(again.open(shares) && !again.open(two), QStringLiteral("without the token the two others do not open it"));
}

// The page of the token's own Wi-Fi, as a phone opens it
struct TokenPage {
    const Board &b;
    QByteArray language = "en-US,en;q=0.9";
    WebAnswer send(const QByteArray &first, const QByteArray &body = QByteArray()) const
    {
        QTcpSocket s;
        s.connectToHost(QHostAddress(b.address), b.port);
        WebAnswer a;
        if (!waitFor([&] { return s.state() == QAbstractSocket::ConnectedState; }, 1000))
            return a;
        s.write(first + " HTTP/1.1\r\nHost: 192.168.4.1\r\nAccept-Language: " + language + "\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        waitFor([&] { return s.state() == QAbstractSocket::UnconnectedState; }, 5000);
        const QByteArray all = s.readAll();
        const qsizetype end = all.indexOf("\r\n\r\n");
        a.head = all.left(end);
        a.body = all.mid(end + 4);
        a.status = a.head.split(' ').value(1).toInt();
        return a;
    }
    QString text() const { return send("GET /").text(); }
    int choose(const QString &name, const QString &password, const QString &other = QString()) const
    {
        const auto coded = [](const QString &t) { return QUrl::toPercentEncoding(t); };
        return send("POST /", "name=" + coded(name) + "&other=" + coded(other) + "&password=" + coded(password)).status;
    }
};

static void testSetup(const QString &tmp)
{
    std::printf("== the token's own Wi-Fi and its page\n");
    const quint16 port = freeUdpPort();
    const QString dir = tmp + QStringLiteral("/fresh"), odd = QStringLiteral("<script>\"Caf\u00e9\" & 'Bar'"), hidden = QStringLiteral("Hidden & Co.");
    QDir().mkpath(dir);
    // (the strongest first; one name twice, one that wants to be a part of the page, one without a name)
    writeAll(dir + QStringLiteral("/air"), QStringLiteral("Next Door\tnot for you\t11\nHome\thome password\t6\nHome\thome password\t1\n%1\todd password\t3\nOpen House\t\t6\n\t\t1\n").arg(odd).toUtf8());
    Board b(dir, port, QStringLiteral("127.0.0.2"), 10, true);
    TokenPage page{b};
    check(b.log.contains(QStringLiteral("[own Wi-Fi: Quillbinder Token %1, channel 11, WPA2 and WPA3]").arg(b.name())) && b.says("[every name (*) is 192.168.4.1]"), QStringLiteral("it knows no Wi-Fi: it opens its own, with its name"), b.log);
    b.light();
    pause(1000);
    const auto light = b.light();
    check(light.second >= 12 && light.second <= 28, QStringLiteral("... and its light is on, with a short gap each second"), QString::number(light.second));
    WebAnswer a = page.send("GET /");
    const QString first = a.text();
    check(a.status == 200 && a.header("Cache-Control") == "no-store" && a.header("Content-Type") == "text/html; charset=utf-8" && first.contains(QLatin1String("Which Wi-Fi is the token to use?")) && first.contains(b.name()), QStringLiteral("the page asks for the Wi-Fi"), first);
    check(first.count(QLatin1String("value=\"Home\"")) == 1 && first.count(QLatin1String("type=\"radio\"")) == 5 && first.contains(QLatin1String("value=\"Next Door\" checked")) && first.count(QLatin1String(" checked>")) == 1,
          QStringLiteral("each Wi-Fi stands there once, the strongest one is chosen"), first);
    check(!first.contains(QLatin1String("<script")) && first.contains(QStringLiteral("value=\"&lt;script>&quot;Caf\u00e9&quot; &amp; 'Bar'\"")), QStringLiteral("a name out of the air stays a name"), first);
    a = page.send("GET /generate_204");
    check(a.status == 302 && a.header("Location") == "http://192.168.4.1/", QStringLiteral("whatever else the phone asks for leads to the page"), QString::fromLatin1(a.head));
    page.language = "de-DE,de;q=0.9";
    const QString german = page.text();
    check(german.contains(QLatin1String("Welches WLAN soll das Token benutzen?")) && german.contains(QLatin1String("Verbinden")) && !german.contains(QLatin1String("Which")) && !german.contains(QLatin1String("Connect")), QStringLiteral("the page is German for a German phone"), german);
    page.language = "en";
    check(sendRaw(tokenwire::Hello::make("some other server").packet(), b).isEmpty(), QStringLiteral("no server can pair with it yet"));

    check(page.choose(QStringLiteral("Home"), QStringLiteral("short")) == 303 && page.text().contains(QLatin1String("8 characters or more")), QStringLiteral("a password that is too short is not tried"));
    check(page.choose(QString(), QStringLiteral("home password")) == 303 && page.text().contains(QLatin1String("Please choose a Wi-Fi")) && !b.says("It tries the Wi-Fi"), QStringLiteral("... nor a Wi-Fi without a name"));
    check(page.choose(QStringLiteral("Home"), QStringLiteral("wrong password")) == 303, QStringLiteral("a wrong password"));
    const QString trying = page.text();
    check(trying.contains(QLatin1String("The token tries the Wi-Fi \"Home\"")) && trying.contains(QLatin1String("http-equiv=\"refresh\"")) && !trying.contains(QLatin1String("wrong password")), QStringLiteral("the page says that it tries"), trying);
    check(page.send("POST /", "name=Open+House&password=").status == 303 && page.text().contains(QLatin1String("\"Home\"")), QStringLiteral("... and takes no other one meanwhile"));
    pause(2200);
    check(!b.says("It did not get into the Wi-Fi"), QStringLiteral("it gives the Wi-Fi half a minute"), b.log);
    check(waitFor([&] { return b.says("It did not get into the Wi-Fi"); }, 8000) && page.text().contains(QLatin1String("The token did not get into this Wi-Fi")) && page.text().contains(QLatin1String("value=\"Home\" checked")) && !QFileInfo::exists(b.wifiFile()),
          QStringLiteral("it says that this did not work, keeps the choice, and remembers nothing"), page.text());
    b.log.clear();
    check(page.send("POST /look").status == 303 && page.text().contains(QLatin1String("looks which Wi-Fis there are")) && waitFor([&] { return page.text().contains(QLatin1String("Which Wi-Fi")); }), QStringLiteral("it can look again"));
    check(page.choose(QStringLiteral("Home"), QStringLiteral("home password")) == 303 && waitFor([&] { return b.says("and keeps it"); }, 5000), QStringLiteral("the right password"), b.log);
    const QString done = page.text();
    check(done.contains(QLatin1String("The token is in the Wi-Fi \"Home\"")) && done.contains(QLatin1String("Look for a Token")) && !done.contains(QLatin1String("home password")), QStringLiteral("the page says so, and what comes next"), done);
    const QByteArray kept = readAll(b.wifiFile());
    check(kept.size() == 98 && kept.startsWith(QByteArray("Home\0", 5)) && kept.mid(33).startsWith(QByteArray("home password\0", 14)), QStringLiteral("it is kept"));
    check(waitFor([&] { return b.says("It is in the Wi-Fi. Its address:"); }, 8000) && page.send("GET /").status == 0, QStringLiteral("half a minute later its own Wi-Fi and the page are gone"), b.log);

    // set up again: the button for five seconds
    Asker s(linkTo(port));
    b.press();
    check(s.pair() == TokenLink::Pairing::Done && s.paired.size() == 1, QStringLiteral("it is paired"), b.log);
    if (s.paired.isEmpty())
        return;
    const Token t = s.paired.at(0);
    const tokenwire::Lock lock = tokenwire::newLock(t);
    const auto works = [&] { return s.ask({{t, lock.point}}).value(t.id()) == lock.shared; };
    check(works(), QStringLiteral("... and asked"));
    const QByteArray secret = b.secret();
    const auto openAgain = [&] {
        b.log.clear();
        b.tell("hold 6000");
        return waitFor([&] { return b.says("Its own Wi-Fi is open"); }, 5000);
    };
    check(openAgain() && b.says("It is paired with a server") && !works(), QStringLiteral("the button for five seconds: its own Wi-Fi opens again"), b.log);
    check(page.text().contains(QLatin1String("value=\"Home\" checked")) && !page.text().contains(QLatin1String("home password")), QStringLiteral("the page shows the Wi-Fi that it knows, and not the password"), page.text());
    b.log.clear();
    b.tell("power");
    check(waitFor([&] { return b.says("It is in the Wi-Fi. Its address:"); }, 5000) && works(), QStringLiteral("a power cut: it is back in the Wi-Fi it knows"), b.log);
    check(openAgain() && page.choose(QString(), QStringLiteral("hidden password"), hidden) == 303 && waitFor([&] { return b.says("It did not get into the Wi-Fi"); }, 8000), QStringLiteral("another name is typed, of a Wi-Fi that is not there"), b.log);
    check(page.text().contains(QLatin1String("id=\"other\" checked")) && page.text().contains(QLatin1String("value=\"Hidden &amp; Co.\"")) && readAll(b.wifiFile()) == kept, QStringLiteral("... the name stays in the page, and the old Wi-Fi in its memory"), page.text());
    check(waitFor([&] { return b.says("Nobody has set it up"); }, 70000) && waitFor([&] { return b.says("It is in the Wi-Fi. Its address:"); }, 5000) && works(), QStringLiteral("after ten minutes it goes back to that by itself"), b.log);
    check(openAgain() && page.choose(QStringLiteral("Open House"), QString()) == 303 && waitFor([&] { return b.says("and keeps it"); }, 5000), QStringLiteral("another Wi-Fi, one without a password"), b.log);
    check(page.text().contains(QLatin1String("paired with its server as before")) && waitFor([&] { return b.says("It is in the Wi-Fi. Its address:"); }, 8000) && b.secret() == secret && works(), QStringLiteral("... and it is still paired, with the same number"), b.log);

    // all new, out of its setup page as well
    check(openAgain(), QStringLiteral("once more"));
    b.log.clear();
    b.tell("hold");
    check(waitFor([&] { return b.says("It is made new"); }, 5000), QStringLiteral("ten seconds: all is forgotten"), b.log);
    b.tell("free");
    check(waitFor([&] { return b.says("Its own Wi-Fi is open"); }, 5000) && b.says("It is not paired with a server yet") && b.secret() != secret && !QFileInfo::exists(b.wifiFile()) && page.text().contains(QLatin1String("value=\"Next Door\" checked")),
          QStringLiteral("... the Wi-Fi, the server, and the number"), b.log);
    check(!b.log.contains(QLatin1String("password")), QStringLiteral("no password goes over the serial port"), b.log);
}

static void testBoard(const QString &tmp)
{
    std::printf("== the token's program\n");
    const quint16 port = freeUdpPort();
    Asker a(linkTo(port));
    check(a.pair() == TokenLink::Pairing::NotFound, QStringLiteral("no token: the search ends by itself"));
    Board b(tmp + QStringLiteral("/one"), port, QStringLiteral("127.0.0.2"));
    check(!b.name().isEmpty() && b.secret().size() == 32, QStringLiteral("at its first start the token makes a secret number of its own"), b.log);
    b.light();
    pause(2300);
    check(b.light().second >= 2, QStringLiteral("not paired: the light goes on and off slowly"));
    check(a.pair() == TokenLink::Pairing::NotFound && a.paired.isEmpty(), QStringLiteral("without its button it does not answer"));
    const auto hello = tokenwire::Hello::make("some other server").packet();
    check(sendRaw(hello, b).isEmpty(), QStringLiteral("... and says nothing at all"));
    b.press();
    b.light();
    pause(1000);
    check(b.light().second >= 6, QStringLiteral("the button was pressed: the light blinks quickly"));
    check(a.pair() == TokenLink::Pairing::Done && a.paired.size() == 1 && a.paired.at(0).address == QLatin1String("127.0.0.2") && a.paired.at(0).name() == b.name(), QStringLiteral("... and the server finds it, with the name that it says itself"), b.log);
    check(b.says("It is paired with the server") && b.light().first, QStringLiteral("the light is on for a while"), b.log);
    if (a.paired.isEmpty())
        return;
    const Token t = a.paired.at(0);
    check(sendRaw(hello, b).isEmpty(), QStringLiteral("after that no other server can pair with it"));

    const tokenwire::Lock lock = tokenwire::newLock(t);
    check(a.ask({{t, lock.point}}).value(t.id()) == lock.shared, QStringLiteral("it is asked, and brings what opens the lock"));
    Token stranger = t;
    stranger.auth = randomBytes(32);
    check(a.ask({{stranger, lock.point}}).isEmpty(), QStringLiteral("who does not know the common key gets no answer"));
    const QByteArray q = tokenwire::ask(t, lock.point).packet;
    check(sendRaw(q, b).size() == 94 && sendRaw(q.left(93), b).isEmpty() && sendRaw(q + 'x', b).isEmpty() && sendRaw(QByteArray(1400, 'Q'), b).isEmpty() && sendRaw("Q", b).isEmpty(), QStringLiteral("only a packet that is exactly right is answered"));
    for (int i = 0; i < 300; ++i) {
        QByteArray w = i % 3 ? q : hello;
        for (int k = 0; k <= i % 5; ++k)
            w[QRandomGenerator::global()->bounded(int(w.size()))] = char(QRandomGenerator::global()->bounded(256));
        QUdpSocket s;
        s.writeDatagram(w, QHostAddress(b.address), b.port);
    }
    check(waitFor([&] { return a.ask({{t, lock.point}}).value(t.id()) == lock.shared; }, 5000), QStringLiteral("after 300 broken packets it still works"));

    // the power goes, and the router gives it another address
    b.off();
    check(a.ask({{t, lock.point}}).isEmpty(), QStringLiteral("without power there is no answer"));
    b.address = QStringLiteral("127.0.0.3");
    b.log.clear();
    b.on();
    check(b.says("It is paired with a server") && a.ask({{t, lock.point}}).value(t.id()) == lock.shared && a.from.constLast() == QLatin1String("127.0.0.3"), QStringLiteral("it starts again, at another address, and is found there"), a.from.join(QLatin1Char(' ')));
    b.tell("wifi off");
    waitFor([&] { return b.says("The Wi-Fi is gone"); });
    b.light();
    pause(1100);
    check(a.ask({{t, lock.point}}).isEmpty() && b.light().second >= 3, QStringLiteral("without Wi-Fi it says so with its light"));
    b.tell("wifi on");
    pause(100);
    check(a.ask({{t, lock.point}}).value(t.id()) == lock.shared, QStringLiteral("... and goes on when the Wi-Fi is back"));

    // two boards
    Board c(tmp + QStringLiteral("/two"), port, QStringLiteral("127.0.0.4"));
    check(c.name() != b.name() && c.secret() != b.secret(), QStringLiteral("a second board has another number"));
    b.press();
    c.press();
    check(a.pair() == TokenLink::Pairing::Several && a.paired.size() == 1, QStringLiteral("the buttons of two boards were pressed: none is taken"));
    check(a.ask({{t, lock.point}}).value(t.id()) == lock.shared, QStringLiteral("... and the pairing that was there still counts"));
    c.off();
    c.on();
    c.press();
    b.off();
    check(a.pair(QStringLiteral("127.0.0.4")) == TokenLink::Pairing::Done && a.paired.size() == 2 && a.paired.at(1).name() == c.name(), QStringLiteral("the second one alone is paired, by the address that was typed"));
    b.on();
    if (a.paired.size() == 2) {
        const tokenwire::Lock spare = tokenwire::newLock(a.paired.at(1));
        const auto got = a.ask({{t, lock.point}, {a.paired.at(1), spare.point}});
        check(got.value(t.id()) == lock.shared && got.value(a.paired.at(1).id()) == spare.shared, QStringLiteral("both are asked at once"));
    }
    // the time of the button is over; a board is made new
    Board d(tmp + QStringLiteral("/three"), port, QStringLiteral("127.0.0.5"), 60);
    d.press();
    check(waitFor([&] { return d.says("No server has paired with it"); }, 6000) && sendRaw(hello, d).isEmpty(), QStringLiteral("two minutes after the button nobody can pair any more"), d.log);
    const QByteArray before = d.secret();
    const QString name = d.name();
    d.log.clear();
    d.tell("hold");
    check(waitFor([&] { return d.says("It is made new"); }, 5000), QStringLiteral("the button is held for ten seconds: the token is made new"), d.log);
    d.tell("free");
    check(waitFor([&] { return d.says("It is not paired with a server yet") && d.says("Its own Wi-Fi is open"); }, 5000) && d.secret().size() == 32 && d.secret() != before && d.name() != name, QStringLiteral("... with another number and another name, and asks for the Wi-Fi again"), d.log);
    const QString all = b.log + c.log + d.log;
    check(!all.contains(QString::fromLatin1(b.secret().toHex()), Qt::CaseInsensitive), QStringLiteral("no token writes its number on the serial port"));
    check(TokenLink::isAddress(QStringLiteral("192.168.178.40")) && TokenLink::isAddress(QStringLiteral("10.0.0.7")) && !TokenLink::isAddress(QStringLiteral("8.8.8.8")) && !TokenLink::isAddress(QStringLiteral("router"))
              && !TokenLink::isAddress(QStringLiteral("192.168.1")) && !TokenLink::isAddress(QString()),
          QStringLiteral("only an address of a home network can be typed"));
}

// ================================================================ the real server

static void testLocks(const QString &tmp)
{
    std::printf("== a token is a lock of the real server\n");
    if (!crypto::available()) {
        check(true, QStringLiteral("(this build has no encryption)"));
        return;
    }
    QString err;
    const Made m = makeProject(tmp + QStringLiteral("/mine"), QStringLiteral("Night Ferry"));
    check(crypto::encryptFolder(m.folder, keys().pair(), {}, &err), QStringLiteral("an encrypted project"), [&] { return err; });
    const quint16 port = freeUdpPort();
    Server s(tmp + QStringLiteral("/nas"));
    s.env = {{QStringLiteral("QUILLBINDER_PASSWORD"), QStringLiteral("page password")}, {QStringLiteral("QB_TEST_NAS_VAULT_PORT"), QString::number(freePort())},
             {QStringLiteral("QB_TEST_NAS_LOOK_MS"), QStringLiteral("400")}, {QStringLiteral("QB_TEST_NAS_GONE_MS"), QStringLiteral("2500")},
             {QStringLiteral("QB_TEST_NAS_TOKEN_PORT"), QString::number(port)}};
    check(s.start(), QStringLiteral("the server runs"), s.log);
    Browser b{s.page};
    Dev desk(tmp, QStringLiteral("Desk"));
    Changes changes;
    changes.of(desk.svc.get());
    check(b.login(QStringLiteral("page password")) && letIn(b, s, desk, &err), QStringLiteral("a device is let in"), [&] { return err; });
    const QString server = desk.serverId();
    LocksForm f{b};
    check(waitFor([&] { return f.knows(ownKey()); }), QStringLiteral("(the page has the device's key)"));
    const auto tokens = [&] { return b.get("/locks/tokens").text(); };
    const auto look = [&](const QString &address = QString()) { return f.post("/locks/token/look", {{QStringLiteral("devices"), QStringLiteral("1")}, {QStringLiteral("tokenaddress"), address}}).status == 303; };
    check(b.get("/locks").text().contains(QLatin1String("Look for a Token")) && f.set(false, QString(), true) && f.live().contains(QLatin1String("No token is paired yet")), QStringLiteral("a token as the lock, and none is paired: the page says so"), [&] { return f.live(); });

    Board one(tmp + QStringLiteral("/one"), port, QStringLiteral("127.0.0.2"));
    check(look() && tokens().contains(QLatin1String("id=\"looking\"")), QStringLiteral("the page looks for a token"), [&] { return tokens(); });
    check(b.get("/locks").text().contains(QLatin1String("name=\"board\" value=\"1\" checked")) && b.get("/locks").text().contains(QLatin1String("name=\"devices\" value=\"1\" checked")), QStringLiteral("... and what was chosen in the form stays"));
    pause(700);
    check(tokens().contains(QLatin1String("id=\"looking\"")), QStringLiteral("nothing happens without the button"));
    one.press();
    check(waitFor([&] { return tokens().contains(QLatin1String("id=\"paired\"")) && tokens().contains(QStringLiteral("Token %1").arg(one.name())); }), QStringLiteral("the button: the token stands on the page, with its name"), [&] { return tokens() + one.log; });
    one.off();
    check(f.set(false, QString(), true) && waitFor([&] { return f.live().contains(QLatin1String("Nothing was changed")); }) && !QFileInfo::exists(s.data + QStringLiteral("/encrypted/locks.json")), QStringLiteral("the token has no power: no locks are made with it"), [&] { return f.live(); });
    one.on();
    check(f.set(false, QString(), true) && waitFor([&] { return f.live().contains(QLatin1String("id=\"done\"")); }), QStringLiteral("the token is the only lock"), [&] { return f.live() + s.log; });
    if (failures)
        return;
    check(waitFor([&] { return pageSays(b) == QLatin1String("open") && b.live().contains(QLatin1String("Locks: the token")); }), QStringLiteral("... and open"), [&] { return b.live(); });
    check(waitFor([&] { return desk.svc->vaultOf(server).open && !desk.svc->vaultOf(server).peer.isEmpty(); }) && putOn(desk, m.folder, &err), QStringLiteral("an encrypted project goes to the server"), [&] { return err; });
    const QString vault = desk.svc->vaultOf(server).peer;
    RegistryEntry e;
    desk.svc->registry()->findByFolder(m.folder, &e);
    const auto host = [&] {
        const Authority *a = desk.svc->authority(e.uuid);
        return a ? a->host() : QString();
    };
    check(waitFor([&] { return host() == vault; }), QStringLiteral("... which leads it"));
    check(filesWith(s.data, {one.secret(), one.secret().toBase64()}).isEmpty(), QStringLiteral("the token's number is nowhere on the server"));

    std::printf("== the token goes and comes back\n");
    one.off();
    check(waitFor([&] { return b.live().contains(QLatin1String("The token does not answer")); }) && pageSays(b) == QLatin1String("open"), QStringLiteral("a short while nothing is closed, and the page says that it is missing"), [&] { return b.live(); });
    one.on();
    pause(3500);
    check(pageSays(b) == QLatin1String("open") && !b.live().contains(QLatin1String("The token does not answer")), QStringLiteral("it was back in time"), [&] { return b.live() + s.log; });
    one.off();
    check(waitFor([&] { return pageSays(b) == QLatin1String("closed"); }, 20000), QStringLiteral("gone for longer: the server closes"), [&] { return b.live(); });
    check(waitFor([&] { return host() == desk.id->deviceId(); }, 5000), QStringLiteral("it handed the project over before"), [&] { return host(); });
    check(b.live().contains(QLatin1String("Token (ESP32)</h3>")) && b.live().contains(QLatin1String("The token does not answer")), QStringLiteral("the page says what is missing"), [&] { return b.live(); });
    one.on();
    check(waitFor([&] { return pageSays(b) == QLatin1String("open"); }), QStringLiteral("it is back: the server opens by itself"), [&] { return b.live() + (s.readLog(), s.log); });
    s.stop();
    desk.svc->stop();
    check(s.start() && (b.cookie.clear(), b.login(QStringLiteral("page password"))) && waitFor([&] { return pageSays(b) == QLatin1String("open"); }), QStringLiteral("the server starts again: the token alone opens it, without any device"), [&] { return b.live() + s.log; });
    desk.svc->start(&err);

    std::printf("== a spare token\n");
    Board two(tmp + QStringLiteral("/two"), port, QStringLiteral("127.0.0.4"));
    check(waitFor([&] { return f.knows(ownKey()); }, 20000) && look() && (two.press(), waitFor([&] { return tokens().contains(QStringLiteral("Token %1").arg(two.name())); })) && tokens().contains(QLatin1String("as soon as you press Change the Locks")),
          QStringLiteral("a second one is paired while it is open"), [&] { return tokens(); });
    check(f.set(false, QString(), true) && waitFor([&] { return f.live().contains(QLatin1String("id=\"done\"")); }), QStringLiteral("... and counts after \"Change the Locks\""), [&] { return f.live(); });
    one.off();
    pause(4000);
    check(pageSays(b) == QLatin1String("open") && b.live().contains(QLatin1String("Locks: the token")) && !b.live().contains(QLatin1String("The token does not answer")), QStringLiteral("the first one is gone: the spare one is enough"), [&] { return b.live(); });
    check(waitFor([&] { return tokens().contains(QLatin1String("It does not answer. Last seen")); }) && tokens().contains(QLatin1String("It is there.")), QStringLiteral("the page of the locks shows which one is missing"), [&] { return tokens(); });
    b.get("/");
    check(f.post("/locks/token/off", {{QStringLiteral("which"), one.name()}}).status == 303 && tokens().contains(QLatin1String("Comes off the list")) && f.set(false, QString(), true) && waitFor([&] { return f.live().contains(QLatin1String("id=\"done\"")); }) && !tokens().contains(one.name()),
          QStringLiteral("the lost one is taken off the list"), [&] { return tokens() + f.live(); });
    two.off();
    one.on();
    check(waitFor([&] { return pageSays(b) == QLatin1String("closed"); }, 20000), QStringLiteral("... and does not keep the server open any more"), [&] { return b.live(); });
    two.on();
    check(waitFor([&] { return pageSays(b) == QLatin1String("open"); }), QStringLiteral("the other one opens it"), [&] { return b.live(); });

    std::printf("== all three locks\n");
    const QString keyFile = tmp + QStringLiteral("/quillbinder-key.txt");
    const QByteArray content = f.post("/locks/keyfile").body;
    const auto putKey = [&] {
        QFile k(keyFile);
        k.open(QIODevice::WriteOnly);
        k.write(content);
    };
    putKey();
    b.get("/");
    check(waitFor([&] { return f.knows(ownKey()); }) && f.set(true, QStringLiteral("test:") + keyFile, true) && waitFor([&] { return f.live().contains(QLatin1String("id=\"done\"")); }), QStringLiteral("token, devices, and key file"), [&] { return f.live(); });
    check(waitFor([&] { return b.live().contains(QLatin1String("Locks: the token + your own devices + the key file")); }), QStringLiteral("the page names all three"), [&] { return b.live(); });
    two.off();
    QFile::remove(keyFile);
    s.stop();
    check(s.start() && (b.cookie.clear(), b.login(QStringLiteral("page password"))) && waitFor([&] { return b.live().contains(QLatin1String("Your own devices</h3><p class=\"good\">Open")); }, 20000) && pageSays(b) == QLatin1String("closed"), QStringLiteral("after a start the device alone does not open it"), [&] { return b.live(); });
    two.on();
    check(waitFor([&] { return b.live().contains(QLatin1String("Token (ESP32)</h3><p class=\"good\">Open")); }), QStringLiteral("... nor the device and the token"), [&] { return b.live(); });
    pause(1000);
    check(pageSays(b) == QLatin1String("closed"), QStringLiteral("(it stays closed)"));
    putKey();
    check(waitFor([&] { return pageSays(b) == QLatin1String("open"); }), QStringLiteral("with the key file all three are there: it opens"), [&] { return b.live(); });
    check(waitFor([&] { return host() == vault; }, 90000), QStringLiteral("... and leads the project again"), [&] { return host() + QLatin1Char('\n') + (s.readLog(), s.log.right(2500)); });
    b.language = "de";
    const QString german = b.live() + b.get("/locks").text() + tokens();
    check(german.contains(QLatin1String("das Token")) && !german.contains(QLatin1String("the token")) && !german.contains(QLatin1String("Look for")), QStringLiteral("the page is German for a German browser"), german);
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("HOME", home.path().toUtf8());
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0112tTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0112tTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    AppSettings::instance().load();

    const QStringList parts = qEnvironmentVariable("QB_V0112T_PART").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const auto want = [&](const char *p) { return parts.isEmpty() || parts.contains(QLatin1String(p)); };
    QTemporaryDir work;
    const auto dir = [&](const char *p) {
        const QString d = work.path() + QLatin1Char('/') + QLatin1String(p);
        QDir().mkpath(d);
        return d;
    };
    if (want("wire"))
        testWire();
    if (want("box"))
        testBox(dir("box"));
    if (want("setup"))
        testSetup(dir("setup"));
    if (want("board"))
        testBoard(dir("board"));
    if (net::DeviceIdentity::available() && net::TlsLink::available()) {
        if (want("locks"))
            testLocks(dir("locks"));
    } else {
        check(true, QStringLiteral("(this build has no Botan TLS: the checks with the server are skipped)"));
    }
    std::printf("%d pass\n%d failure(s)\n", passes, failures);
    return failures ? 1 : 0;
}
