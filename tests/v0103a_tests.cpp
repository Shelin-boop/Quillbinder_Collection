// The functions of 0.103.0 that have no suite of their own (xvfb-run -a ./qb_v0103a_tests /tmp/shots; exit code = number of failed checks):
//   - 212: where the saved secrets are kept: the system's key store or a Quillbinder PIN: the question, the choice in the options,
//     moving them both ways, a wrong PIN, a damaged file, a forgotten PIN, and that nothing is ever written in plain
//   - 211: the note while the key store is waited for is no window
//   - 209, 210: the options' row of points without a scroll bar, and no second scroll bar beside a page's own
#include "core/WanEngine.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/Passphrase.h"
#include "core/crypto/Wallet.h"
#include "ui/AppSettings.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncWallet.h"
#include "ui/OptionsDialog.h"
#include "ui/ProjectCryptoUi.h"
#include "ui/SecretPlace.h"
#include "ui/Theme.h"
#include "ui/ToolHost.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QVBoxLayout>
#include <cstdio>

using namespace qb;
using crypto::KeyStore;
using crypto::Wallet;
using Place = crypto::KeyStore::Place;
using KS = crypto::KeyStore::Status;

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
static void shot(QWidget *w, const QString &name) { w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png")); }
static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
}
static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// the writer, as the checks play it: what is answered when the PIN is asked for
static QString g_pin = QStringLiteral("mk7pq2xz");
static bool g_answers = true;
static int g_asked = 0;
static void playWriter()
{
    Wallet::setUnlockHandler([](bool, QString *pin) {
        ++g_asked;
        if (!g_answers)
            return false;
        *pin = g_pin;
        return true;
    });
}
// answers the modal windows of the program while it runs
struct Windows {
    QTimer timer;
    std::function<void(QWidget *)> answer;
    explicit Windows(std::function<void(QWidget *)> a) : answer(std::move(a))
    {
        timer.setInterval(60);
        QObject::connect(&timer, &QTimer::timeout, [this] {
            // (not in the timer's own call: a window that opens another one would stop the timer until both are closed)
            if (QWidget *w = QApplication::activeModalWidget())
                QTimer::singleShot(0, w, [this, w] { answer(w); });
        });
        timer.start();
    }
};
static void press(QWidget *w, const char *name)
{
    if (auto *b = w->findChild<QAbstractButton *>(QLatin1String(name)))
        b->click();
}
static void press(QWidget *w, QDialogButtonBox::StandardButton which)
{
    if (auto *b = w->findChild<QDialogButtonBox *>())
        if (b->button(which))
            b->button(which)->click();
}

static void pinRuleTests()
{
    std::printf("== what a PIN must be\n");
    QStringList wrong;
    for (const char *good : {"mk7pq2xz", "sonne4711x", "Tannen-Weg 9", "kaffee am see 3"})
        if (!crypto::passphrase::checkPin(QLatin1String(good)).ok)
            wrong << QLatin1String(good);
    for (const char *bad : {"", "abc1", "a1b2c3d", "12345678", "73829104", "aaaaaaaa", "aaaaaaa1", "abcdefgh", "password", "qwertyui", "abababab"})
        if (crypto::passphrase::checkPin(QLatin1String(bad)).ok || crypto::passphrase::checkPin(QLatin1String(bad)).reason.isEmpty())
            wrong << QLatin1String(bad);
    check(wrong.isEmpty(), QStringLiteral("item 212: a PIN has at least 8 characters with a letter, and is not easy to guess"), wrong.join(QLatin1Char(' ')));
}

// the first question (nothing was chosen yet, nothing is kept yet)
static void askTests()
{
    std::printf("== the question, the first time\n");
    playWriter();
    int shown = 0;
    bool cancel = true;
    Place pick = Place::System;
    secretplace::hooks().choose = [&](Place *p) {
        ++shown;
        *p = pick;
        return !cancel;
    };
    check(!KeyStore::placeChosen() && KeyStore::place() == Place::System && !secretplace::anythingKept(), QStringLiteral("at first: the system's key store, not chosen"));
    check(!secretplace::ask(nullptr) && shown == 1 && !KeyStore::placeChosen(), QStringLiteral("the question canceled: nothing is kept, nothing is chosen"));
    cancel = false;
    pick = Place::Pin;
    g_answers = false;
    check(!secretplace::ask(nullptr) && !KeyStore::placeChosen() && !Wallet::standard().exists(), QStringLiteral("a PIN, but none is typed: nothing is chosen"));
    g_answers = true;
    // the window itself
    secretplace::hooks().choose = nullptr;
    qunsetenv("QB_NO_DIALOGS");
    qunsetenv("QB_TEST_KEYSTORE"); // (the program's key store was made from it already: askTests is after its first use)
    QStringList seen;
    {
        Windows w([&](QWidget *d) {
            seen << d->objectName();
            if (d->objectName() != QLatin1String("secretPlaceDialog"))
                return;
            shot(d, QStringLiteral("secret-place"));
            QStringList lines;
            for (QLabel *l : d->findChildren<QLabel *>())
                lines << l->text();
            check(lines.contains(QStringLiteral("Can open with your login, so you type nothing extra. If it is locked, your system asks for its password in its own window."))
                      && lines.contains(QStringLiteral("Works without your system's key store. If you forget it, you have to set up your saved secrets again.")),
                  QStringLiteral("the window names both places with what speaks for and against them"), lines.join(QLatin1Char('|')));
            auto *sys = d->findChild<QRadioButton *>(QStringLiteral("placeSystem"));
            check(sys && sys->isChecked(), QStringLiteral("... with the system's key store chosen"));
            press(d, QDialogButtonBox::Ok);
        });
        check(secretplace::ask(nullptr) && KeyStore::placeChosen() && KeyStore::place() == Place::System, QStringLiteral("OK: the system's key store"), seen.join(QLatin1Char(' ')));
        seen.clear();
        check(secretplace::ask(nullptr) && seen.isEmpty(), QStringLiteral("it is asked once"));
    }
    qputenv("QB_NO_DIALOGS", "1");
}

// the secrets of this device: what is kept under which name
static QMap<QString, QByteArray> secrets()
{
    QMap<QString, QByteArray> m;
    m.insert(collab::net::DeviceIdentity::keyEntry(), "device-secret-0123456789");
    m.insert(wan::keyEntry(), "internet-secret-0123456789");
    m.insert(KeyStore::passphraseEntry(QStringLiteral("0123456789ABCDEF0123456789ABCDEF01234567")), "the words of the key");
    m.insert(livesync::wanSecretEntry(QStringLiteral("sync.example.org")), "server-secret-0123456789");
    return m;
}
static int keptIn(KeyStore &store)
{
    int n = 0;
    const auto all = secrets();
    for (auto it = all.begin(); it != all.end(); ++it) {
        QByteArray out;
        n += store.read(it.key(), &out) == KS::Ok && out == it.value();
    }
    return n;
}
// a secret or the PIN in plain in any file below the program's folders
static QStringList plainIn(const QString &root, bool systemStoreToo)
{
    QStringList found;
    QDirIterator it(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next();
        if (!systemStoreToo && f.endsWith(QLatin1String("/keys.json")))
            continue; // (the stand-in for the system's key store)
        const QByteArray data = readAll(f);
        QList<QByteArray> look = secrets().values();
        look << g_pin.toUtf8();
        for (const QByteArray &s : look)
            if (data.contains(s) || data.contains(s.toBase64()) || data.contains(s.toHex()))
                found << f;
    }
    return found;
}

// a store that takes the first entry and then fails
class FailingStore : public KeyStore {
public:
    QMap<QString, QByteArray> map;
    int writes = 0;
    QString name() const override { return QStringLiteral("failing"); }
    Status write(const QString &e, const QByteArray &s, QString *error) override
    {
        if (++writes > 1) {
            if (error)
                *error = QStringLiteral("the store is full");
            return KS::Failed;
        }
        map.insert(e, s);
        return KS::Ok;
    }
    Status read(const QString &e, QByteArray *s, QString *) override
    {
        if (!map.contains(e))
            return KS::NotFound;
        *s = map.value(e);
        return KS::Ok;
    }
    Status remove(const QString &e, QString *) override { return map.remove(e) ? KS::Ok : KS::NotFound; }
};

static void pinTests(const QString &home)
{
    std::printf("== moving the secrets under a PIN, and back\n");
    playWriter();
    KeyStore &sys = KeyStore::at(Place::System);
    crypto::keyfolder::Roles roles;
    roles.mine = QStringLiteral("0123456789ABCDEF0123456789ABCDEF01234567");
    roles.recovery = QStringLiteral("76543210FEDCBA9876543210FEDCBA9876543210");
    crypto::keyfolder::setRoles(roles);
    livesync::setPrefWanServer(QStringLiteral("sync.example.org"));
    const auto all = secrets();
    for (auto it = all.begin(); it != all.end(); ++it)
        KeyStore::system().write(it.key(), it.value());
    check(keptIn(sys) == all.size(), QStringLiteral("(the secrets are in the system's key store)"));
    QStringList missing;
    for (const QString &name : all.keys())
        if (!secretplace::knownEntries().contains(name))
            missing << name;
    check(missing.isEmpty(), QStringLiteral("item 212: every kind of secret this device keeps is known by its name"), missing.join(QLatin1Char('|')));

    // canceled
    QString error, note;
    g_answers = false;
    g_asked = 0;
    check(!secretplace::change(Place::Pin, &error) && error.isEmpty() && g_asked == 1 && KeyStore::place() == Place::System && keptIn(sys) == all.size()
              && !Wallet::standard().exists(),
          QStringLiteral("to a PIN, canceled: nothing is changed"), error);
    g_answers = true;

    // to the PIN
    check(secretplace::change(Place::Pin, &error, &note) && KeyStore::place() == Place::Pin && error.isEmpty() && note.isEmpty(), QStringLiteral("to a PIN"), error + note);
    check(keptIn(sys) == 0 && keptIn(KeyStore::system()) == all.size() && Wallet::standard().exists(), QStringLiteral("... all secrets are under the PIN, and none is left in the key store"),
          QStringLiteral("%1 %2").arg(keptIn(sys)).arg(keptIn(KeyStore::system())));
    check(KeyStore::system().name() == QLatin1String("Quillbinder PIN") && livesync::keyPlaceText().contains(QLatin1String("PIN")), QStringLiteral("... and the program says so"), KeyStore::system().name());
    const QStringList plain = plainIn(home, true);
    check(plain.isEmpty(), QStringLiteral("item 212: no secret and not the PIN stands in plain in any file"), plain.join(QLatin1Char(' ')));
    const int askedSoFar = g_asked;
    check(keptIn(KeyStore::system()) == all.size() && g_asked == askedSoFar, QStringLiteral("the PIN is asked for once in a session"));
    QByteArray out;
    check(KeyStore::system().read(QStringLiteral("no such entry"), &out) == KS::NotFound, QStringLiteral("what was never kept is not found"));
    check(KeyStore::system().write(QStringLiteral("later"), "later-secret") == KS::Ok && sys.read(QStringLiteral("later"), &out) == KS::NotFound, QStringLiteral("a new secret goes under the PIN as well"));

    // the next session: a wrong PIN, the right one
    Wallet::standard().lock();
    g_pin = QStringLiteral("wrong-123x");
    g_asked = 0;
    out.clear();
    check(KeyStore::system().read(wan::keyEntry(), &out) == KS::Denied && out.isEmpty() && g_asked == 3, QStringLiteral("a wrong PIN opens nothing (it is asked three times)"), QString::number(g_asked));
    check(KeyStore::system().write(wan::keyEntry(), "other") == KS::Denied && sys.read(wan::keyEntry(), &out) == KS::NotFound,
          QStringLiteral("... and what is to be kept meanwhile goes nowhere else"));
    check(!secretplace::change(Place::System, &error) && KeyStore::place() == Place::Pin && keptIn(sys) == 0 && !error.isEmpty(), QStringLiteral("... nor back to the key store"), error);
    g_pin = QStringLiteral("mk7pq2xz");
    check(KeyStore::system().read(wan::keyEntry(), &out) == KS::Ok && out == all.value(wan::keyEntry()), QStringLiteral("the right PIN opens it"));

    // the PIN changed
    QString why;
    check(Wallet::standard().changePassphrase(QStringLiteral("not it 1234"), QStringLiteral("tannen-77x"), &why) == Wallet::Result::WrongPassphrase
              && Wallet::standard().changePassphrase(g_pin, QStringLiteral("tannen-77x"), &why) == Wallet::Result::Ok,
          QStringLiteral("the PIN is changed only with the one until now"), why);
    Wallet::standard().lock();
    check(KeyStore::system().read(wan::keyEntry(), &out) == KS::Denied, QStringLiteral("... the old one opens nothing then"));
    g_pin = QStringLiteral("tannen-77x");
    check(keptIn(KeyStore::system()) == all.size(), QStringLiteral("... the new one everything"));

    // a damaged file
    const QString file = Wallet::standard().filePath();
    const QByteArray good = readAll(file);
    for (const int at : {2, int(good.size()) / 2, int(good.size()) - 3}) {
        QByteArray bad = good;
        bad[at] = char(bad[at] ^ 0x41);
        Wallet::standard().lock();
        QFile f(file);
        if (f.open(QIODevice::WriteOnly))
            f.write(bad);
        f.close();
        out.clear();
        const KS st = KeyStore::system().read(wan::keyEntry(), &out);
        check(st != KS::Ok && out.isEmpty() && !secretplace::change(Place::System, &error) && KeyStore::place() == Place::Pin && keptIn(sys) == 0 && readAll(file) == bad,
              QStringLiteral("a damaged file (at %1): nothing is read, nothing is changed").arg(at), error);
    }
    Wallet::standard().lock();
    {
        QFile f(file);
        if (f.open(QIODevice::WriteOnly))
            f.write(good);
    }
    check(keptIn(KeyStore::system()) == all.size(), QStringLiteral("(the file as it was)"));

    // and back
    check(secretplace::change(Place::System, &error, &note) && KeyStore::place() == Place::System, QStringLiteral("back to the system's key store"), error + note);
    check(keptIn(sys) == all.size() && sys.read(QStringLiteral("later"), &out) == KS::Ok && out == "later-secret" && !QFileInfo::exists(file),
          QStringLiteral("... all secrets are there again, and the file is gone"), QString::number(keptIn(sys)));
    check(QSettings().value(QStringLiteral("secrets/place")).toString() == QLatin1String("system"), QStringLiteral("... and it stays so"));
    sys.remove(QStringLiteral("later"));

    // a place that does not take them all: none is moved
    FailingStore to;
    check(!KeyStore::moveSecrets(sys, to, all.keys(), nullptr, &error) && error == QLatin1String("the store is full") && to.map.isEmpty() && keptIn(sys) == all.size(),
          QStringLiteral("item 212: a place that takes only a part of the secrets gets none, and they stay where they are"), error);
}

// 0.110.0: a key that a writing tool keeps (the Translation Helper's for DeepL): in the place of all secrets, in no setting, and it
// moves with them
static void toolSecretTests()
{
    std::printf("== a writing tool's key (tool interface 1.7)\n");
    toolhost::Host &host = toolhost::host();
    const QString tool = QStringLiteral("a-tool"), name = QStringLiteral("service"), key = QStringLiteral("tool-key-4711:fx");
    const QString entry = toolhost::Host::secretEntry(tool, name);
    KeyStore &sys = KeyStore::at(Place::System), &pin = KeyStore::at(Place::Pin);
    QString error = QStringLiteral("x");
    QByteArray out;
    check(host.secret(tool, name, &error).isEmpty() && error.isEmpty(), QStringLiteral("nothing is kept at first, which is no error"), error);
    check(host.setSecret(tool, name, key, &error) && error.isEmpty() && host.secret(tool, name, &error) == key, QStringLiteral("a tool's key is kept and read again"), error);
    check(sys.read(entry, &out) == KS::Ok && out == key.toUtf8(), QStringLiteral("... in the key store"));
    QSettings().sync();
    QStringList inSettings;
    for (const QString &k : QSettings().allKeys())
        if (QSettings().value(k).toString().contains(QLatin1String("4711")) || QSettings().value(k).toStringList().join(QLatin1Char(' ')).contains(QLatin1String("4711")))
            inSettings << k;
    check(inSettings.isEmpty(), QStringLiteral("... and in no setting"), inSettings.join(QLatin1Char(' ')));
    check(host.secret(QStringLiteral("another-tool"), name, &error).isEmpty(), QStringLiteral("another tool does not get it"));
    check(!host.setSecret(tool, QStringLiteral("a/b"), key, &error) && !host.setSecret(tool, QString(), key, &error) && host.secret(tool, QStringLiteral("a/b"), &error).isEmpty(),
          QStringLiteral("a name with other characters is refused"));
    check(secretplace::knownEntries().contains(entry), QStringLiteral("a change of the place knows it"));
    if (Wallet::available()) {
        playWriter();
        g_answers = true;
        check(secretplace::change(Place::Pin, &error) && sys.read(entry, &out) == KS::NotFound && pin.read(entry, &out) == KS::Ok && out == key.toUtf8()
                  && host.secret(tool, name, &error) == key,
              QStringLiteral("it moves under the PIN with the others"), error);
        // a place that is not opened: said, and nothing goes elsewhere
        Wallet::standard().lock();
        g_answers = false;
        check(host.secret(tool, name, &error).isEmpty() && !error.isEmpty(), QStringLiteral("a PIN that is not typed: the tool hears why"), error);
        check(!host.setSecret(tool, name, QStringLiteral("other-key"), &error) && sys.read(entry, &out) == KS::NotFound, QStringLiteral("... and a new key goes nowhere else"));
        g_answers = true;
        check(host.secret(tool, name, &error) == key, QStringLiteral("... and the old one is still there"), error);
        check(secretplace::change(Place::System, &error) && host.secret(tool, name, &error) == key, QStringLiteral("... and back to the key store"), error);
    }
    check(host.setSecret(tool, name, QString(), &error) && sys.read(entry, &out) == KS::NotFound && !secretplace::knownEntries().contains(entry)
              && host.secret(tool, name, &error).isEmpty() && error.isEmpty(),
          QStringLiteral("an empty key removes it"), error);
}

static void windowTests()
{
    std::printf("== the windows of the PIN\n");
    const auto all = secrets();
    KeyStore &sys = KeyStore::at(Place::System);
    Wallet::setUnlockHandler(nullptr);
    livesync::installWalletDialogs();
    secretplace::Box box;
    box.resize(560, 300);
    box.show();
    auto *pin = box.findChild<QRadioButton *>(QStringLiteral("secretPlacePin"));
    auto *system = box.findChild<QRadioButton *>(QStringLiteral("secretPlaceSystem"));
    auto *change = box.findChild<QPushButton *>(QStringLiteral("secretPlaceChangePin"));
    check(pin && system && change && system->isChecked() && !pin->isChecked() && !change->isEnabled(), QStringLiteral("the options: the system's key store is chosen"));
    QStringList titles;
    QString type = QStringLiteral("short"), refusal;
    int narrowest = 10000;
    bool accept = true;
    Windows w([&](QWidget *d) {
        auto *dlg = qobject_cast<livesync::WalletPassphraseDialog *>(d);
        if (!dlg)
            return;
        titles << dlg->windowTitle();
        narrowest = qMin(narrowest, dlg->width());
        dlg->findChild<QLineEdit *>(QStringLiteral("walletPass"))->setText(type);
        if (auto *two = dlg->findChild<QLineEdit *>(QStringLiteral("walletPass2")))
            two->setText(type);
        auto *ok = dlg->findChild<QPushButton *>(QStringLiteral("walletOk"));
        if (!ok->isEnabled())
            refusal = dlg->findChild<QLabel *>(QStringLiteral("walletStrength"))->text();
        shot(dlg, dlg->creating() ? QStringLiteral("pin-choose") : QStringLiteral("pin-ask"));
        if (accept && ok->isEnabled())
            ok->click();
        else
            dlg->reject();
    });
    pin->click();
    check(titles == QStringList(QStringLiteral("Choose a Quillbinder PIN")) && refusal.contains(QLatin1String("too short")) && system->isChecked() && KeyStore::place() == Place::System
              && keptIn(sys) == all.size(),
          QStringLiteral("a PIN that is too short is refused; canceled, all is as it was"), titles.join(QLatin1Char(' ')) + refusal);
    type = QStringLiteral("mk7pq2xz");
    g_pin = type;
    titles.clear();
    pin->click();
    check(pin->isChecked() && change->isEnabled() && KeyStore::place() == Place::Pin && keptIn(sys) == 0 && keptIn(KeyStore::system()) == all.size(), QStringLiteral("chosen in the options: the secrets are moved at once"));
    shot(&box, QStringLiteral("secret-place-options"));
    // the next session
    Wallet::standard().lock();
    titles.clear();
    check(keptIn(KeyStore::system()) == all.size() && titles == QStringList(QStringLiteral("Quillbinder PIN")), QStringLiteral("the next session asks for the PIN, once"), titles.join(QLatin1Char(' ')));
    // wrong: the window says so
    Wallet::standard().lock();
    type = QStringLiteral("wrong-123x");
    QStringList notes;
    QByteArray out;
    {
        Windows look([&](QWidget *d) {
            if (auto *l = d->findChild<QLabel *>(QStringLiteral("walletStrength")))
                notes << l->text();
        });
        look.timer.setInterval(20);
        check(KeyStore::system().read(wan::keyEntry(), &out) == KS::Denied, QStringLiteral("(a wrong PIN)"));
    }
    check(notes.contains(QStringLiteral("That is not the PIN. Try again.")), QStringLiteral("a wrong PIN: the window says so when it asks again"), notes.join(QLatin1Char('|')));
    // two that need it at once get one window
    type = g_pin;
    titles.clear();
    Wallet::Result second = Wallet::Result::Failed;
    QTimer::singleShot(10, qApp, [&] { second = Wallet::standard().ensureUnlocked(); });
    const Wallet::Result first = Wallet::standard().ensureUnlocked();
    settle(100);
    check(first == Wallet::Result::Ok && second == Wallet::Result::Ok && titles.size() == 1, QStringLiteral("two that need the PIN at once: one window, one answer for both"), QString::number(titles.size()));
    // canceled: not asked again at once
    Wallet::standard().lock();
    accept = false;
    titles.clear();
    const KS one = KeyStore::system().read(wan::keyEntry(), &out), two = KeyStore::system().read(all.firstKey(), &out);
    check(one == KS::Denied && two == KS::Denied && titles.size() == 1, QStringLiteral("canceled: the next one that needs it does not ask at once"), QString::number(titles.size()));
    settle(2200);
    accept = true;
    // forgotten
    w.timer.stop();
    Wallet::standard().lock();
    const QString file = Wallet::standard().filePath();
    {
        bool pressed = false;
        Windows forgot([&](QWidget *d) {
            if (auto *b = qobject_cast<QMessageBox *>(d)) {
                shot(b, QStringLiteral("pin-forgot"));
                press(b, "walletForgotGo");
            } else if (!pressed) {
                pressed = true;
                press(d, "walletForgot");
            }
        });
        check(KeyStore::system().read(wan::keyEntry(), &out) != KS::Ok, QStringLiteral("(the PIN is forgotten)"));
    }
    check(!QFileInfo::exists(file) && QFileInfo::exists(file + QStringLiteral(".forgotten")), QStringLiteral("Forgot PIN: the file is put aside, not thrown away"));
    check(KeyStore::system().read(wan::keyEntry(), &out) == KS::NotFound, QStringLiteral("... nothing is kept any more, and nothing is asked for that"));
    settle(2100);
    w.timer.start();
    titles.clear();
    check(KeyStore::system().write(wan::keyEntry(), "new") == KS::Ok && titles == QStringList(QStringLiteral("Choose a Quillbinder PIN")), QStringLiteral("... the next secret starts with a new PIN"), titles.join(QLatin1Char(' ')));
    titles.clear();
    box.refresh();
    system->click();
    check(KeyStore::place() == Place::System && system->isChecked() && sys.read(wan::keyEntry(), &out) == KS::Ok && out == "new", QStringLiteral("... and the options bring it back to the key store"));
    check(narrowest >= 460 && narrowest < 10000, QStringLiteral("the PIN's window is wide enough for its title and its sentences"), QString::number(narrowest));
    w.timer.stop();
    Wallet::setUnlockHandler(nullptr);
}

// item 211: the note of the wait for the key store
static void waitTests()
{
    std::printf("== waiting for the key store\n");
    QWidget host;
    host.resize(640, 420);
    auto *v = new QVBoxLayout(&host);
    auto *button = new QPushButton(QStringLiteral("Other"), &host);
    v->addWidget(button);
    auto *edit = new QLineEdit(&host);
    v->addWidget(edit);
    host.show();
    settle(200);
    int clicks = 0;
    QObject::connect(button, &QPushButton::clicked, [&] { ++clicks; });
    auto windows = [] {
        int n = 0;
        for (QWidget *w : QApplication::topLevelWidgets())
            n += w->isVisible();
        return n;
    };
    const int before = windows();
    int during = 0;
    bool inside = false, modal = false, closed = true;
    QElapsedTimer t;
    t.start();
    QTimer::singleShot(200, &host, [&] {
        during = windows();
        inside = host.findChild<QWidget *>(QStringLiteral("keyStoreWait")) != nullptr;
        modal = QApplication::activeModalWidget() != nullptr;
        shot(&host, QStringLiteral("key-store-wait"));
        QTest::mouseClick(button, Qt::LeftButton);
        QTest::keyClicks(edit, QStringLiteral("abc"));
        closed = host.close();
    });
    const bool stopped = ui::waitForKeyStore([&] { return t.elapsed() > 600; });
    check(!stopped && inside && during == before && !modal, QStringLiteral("item 211: the note is inside the program's window; no window comes in front of the key store's"),
          QStringLiteral("%1 windows before, %2 meanwhile").arg(before).arg(during));
    check(clicks == 0 && edit->text().isEmpty() && host.isVisible(), QStringLiteral("... meanwhile nothing else of the program takes the mouse, the keyboard or a close"),
          QStringLiteral("%1 clicks, '%2', visible %3 %4").arg(clicks).arg(edit->text()).arg(host.isVisible()).arg(closed));
    settle(50);
    check(!host.findChild<QWidget *>(QStringLiteral("keyStoreWait")), QStringLiteral("... and it goes when the key store has answered"));
    QTest::mouseClick(button, Qt::LeftButton);
    check(clicks == 1, QStringLiteral("... after which all works again"));
    QTimer::singleShot(200, &host, [&] {
        if (auto *stop = host.findChild<QPushButton *>(QStringLiteral("keyStoreWaitStop")))
            QTest::mouseClick(stop, Qt::LeftButton);
    });
    t.restart();
    check(ui::waitForKeyStore([] { return false; }) && t.elapsed() < 3000, QStringLiteral("Stop waiting ends the wait"));
    host.hide();
    t.restart();
    check(!ui::waitForKeyStore([&] { return t.elapsed() > 200; }), QStringLiteral("without a window of the program's nothing is shown"));
}

static void optionsTests()
{
    std::printf("== the options' window (items 209, 210)\n");
    OptionsDialog od(nullptr, 0);
    od.show();
    settle(250);
    auto *row = od.findChild<QListWidget *>(QStringLiteral("optionPages"));
    check(row != nullptr, QStringLiteral("(the row of points)"));
    if (!row)
        return;
    auto fits = [&] {
        bool in = !row->horizontalScrollBar()->isVisible();
        for (int i = 0; i < row->count(); ++i) {
            const QRect r = row->visualItemRect(row->item(i));
            in = in && r.left() >= 0 && r.right() <= row->viewport()->width() && r.width() >= QFontMetrics(row->font()).horizontalAdvance(row->item(i)->text());
        }
        return in;
    };
    check(fits(), QStringLiteral("item 209: every point is in the row, with its whole name and without a scroll bar (%1 points, %2 px)").arg(row->count()).arg(od.width()));
    QStringList twice;
    for (int s = 0; s < row->count(); ++s) {
        for (const QString &page : od.pageNames(s).isEmpty() ? QStringList(QString()) : od.pageNames(s)) {
            od.showSection(s, page);
            settle(40);
            QList<QScrollArea *> bars;
            for (QScrollArea *a : od.findChildren<QScrollArea *>())
                if (a->isVisible() && a->verticalScrollBar()->isVisible())
                    bars << a;
            for (QScrollArea *a : std::as_const(bars))
                for (QScrollArea *b : std::as_const(bars))
                    if (a != b && a->isAncestorOf(b))
                        twice << row->item(s)->text() + QLatin1Char('/') + page;
        }
    }
    check(twice.isEmpty(), QStringLiteral("item 210: no page has a scroll bar beside another one"), twice.join(QStringLiteral(", ")));
    // longer names (another language): smaller, not cut
    const QStringList longer = {"Allgemein", "Bearbeiten", "Verhalten", "Aussehen", "Korrekturen", "Tastatur", "Weitergabe", QString::fromUtf8("Sicherungen"),
                                QString::fromUtf8("Verschlüsselung"), "Live Sync", "Vorlesen", "Extras"};
    for (int i = 0; i < row->count(); ++i)
        row->item(i)->setText(longer.value(i, QStringLiteral("Werkzeuge")));
    od.resize(od.width() + 1, od.height());
    settle(150);
    check(fits(), QStringLiteral("item 209: ... also with German names"));
    shot(&od, QStringLiteral("options-row"));
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IOLBF, 0);
    QTemporaryDir home;
    qputenv("HOME", (home.path() + QLatin1String("/h")).toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_KEYBOARD_LAYOUT", "us");
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_TEST_KEYSTORE", ("file:" + home.path() + "/keys.json").toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0103aTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0103aTest"));
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.save();
    theme::apply();
    KeyStore::system();
    pinRuleTests();
    if (Wallet::available()) {
        askTests();
        pinTests(home.path());
        windowTests();
    } else {
        check(true, QStringLiteral("(this build has no wallet: the PIN is skipped)"));
    }
    toolSecretTests();
    waitTests();
    optionsTests();
    std::printf("%d failure(s)\n", failures);
    return failures;
}
