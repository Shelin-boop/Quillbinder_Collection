// SPDX-License-Identifier: GPL-3.0-or-later
// Android 0.114.0, what is the tablet's own (./qb_v0114t_tests /tmp/shots; exit code = number of failed checks):
//   - a tablet without a name of the writer's own is "Android Device", not "localhost", also where an earlier version kept "localhost"; a name that the
//     writer gave stays
//   - a tablet has a code of its own in lock files: another tablet that has the project open in a synced folder is another device; what this tablet
//     left behind with 0.113.0, when all tablets had one code, does not keep it out
//   - the recovery sheet, and every window in which its words are typed, is in no screenshot and not in the list of recent apps (Android's flag for the
//     app's window is on while they are in sight, and off again afterwards; the case A-W11 of the system test looks at the screen itself)
#include "android/Mobile.h"
#include "core/Project.h"
#include "core/SyncSafety.h"
#include "core/WorkMarks.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/crypto/KeyStore.h"
#include "ui/AppSettings.h"
#include "ui/DecryptCopyDialog.h"
#include "ui/LiveSyncControl.h"
#include "ui/OptionsDialog.h"
#include "ui/RecoverySheet.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDialog>
#include <QFile>
#include <QJniObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QStyleFactory>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QtCore/qcoreapplication_platform.h>

#include <cstdio>
#include <functional>

using namespace qb;

static int failures = 0;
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

// ================================================================ the name of the tablet
static void names(const QString &W)
{
    std::printf("== the name of a tablet\n");
    const QString own = QStringLiteral("Android Device");
    std::printf("      Android says \"%s\"\n", qPrintable(QSysInfo::machineHostName()));
    check(syncsafe::systemName() == own, QStringLiteral("a tablet is \"Android Device\""), syncsafe::systemName());
    for (const char *none : {"", "  ", "localhost", " LocalHost ", "localhost.localdomain"})
        check(syncsafe::givenName(QLatin1String(none)).isEmpty(), QStringLiteral("\"%1\" is no name of the writer's").arg(QLatin1String(none)));
    for (const char *name : {"Study", "Localhost Tablet", "Android Device", "Tablet 7"})
        check(syncsafe::givenName(QLatin1String(name)) == QLatin1String(name), QStringLiteral("\"%1\" is one").arg(QLatin1String(name)));

    // the files' part (locks, kept copies): File > Options > Saving
    AppSettings &as = AppSettings::instance();
    {
        QSettings s;
        s.setValue(QStringLiteral("app/deviceName"), QStringLiteral("localhost"));
        s.setValue(QStringLiteral("livesync/deviceName"), QStringLiteral("localhost"));
        s.sync();
    }
    as.load();
    check(as.deviceName.isEmpty() && syncsafe::deviceName() == own, QStringLiteral("a kept \"localhost\" is not taken for the writer's name"), as.deviceName + QLatin1String(" / ") + syncsafe::deviceName());
    check(livesync::prefDeviceName() == own, QStringLiteral("... nor in Live Sync"), livesync::prefDeviceName());
    {
        OptionsDialog od(nullptr);
        const auto *files = od.findChild<QLineEdit *>(QStringLiteral("optDeviceName")), *sync = od.findChild<QLineEdit *>(QStringLiteral("liveSyncName"));
        check(files && files->text().isEmpty() && files->placeholderText() == own && sync && sync->text() == own, QStringLiteral("both pages of File > Options show \"Android Device\""),
              files && sync ? files->text() + QLatin1String(" / ") + files->placeholderText() + QLatin1String(" / ") + sync->text() : QStringLiteral("a field is missing"));
    }
    as.deviceName = QStringLiteral("My Tablet");
    as.save();
    livesync::setPrefDeviceName(QStringLiteral("Tablet in the Kitchen"));
    as.load();
    check(syncsafe::deviceName() == QLatin1String("My Tablet") && livesync::prefDeviceName() == QLatin1String("Tablet in the Kitchen"), QStringLiteral("a name that the writer gave stays"),
          syncsafe::deviceName() + QLatin1String(" / ") + livesync::prefDeviceName());
    as.deviceName.clear();
    as.save();
    livesync::setPrefDeviceName(QString());
    as.load();

    // Live Sync's own file, as 0.113.0 wrote it
    if (!collab::net::DeviceIdentity::available()) {
        check(false, QStringLiteral("Live Sync is in this build"));
        return;
    }
    const QString dir = W + QStringLiteral("/livesync"), file = dir + QStringLiteral("/device.json");
    const auto kept = [&](const QString &name) {
        QFile f(file);
        QJsonObject o = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
        f.close();
        if (name.isEmpty())
            return o.value(QStringLiteral("name")).toString();
        o.insert(QStringLiteral("name"), name);
        return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) > 0 ? name : QString();
    };
    QString why, id;
    crypto::KeyStore &keys = crypto::KeyStore::system();
    if (const auto made = collab::net::DeviceIdentity::loadOrCreate(dir, keys, &why)) {
        id = made->deviceId();
        check(made->name() == own && kept(QString()) == own, QStringLiteral("a new device is \"Android Device\" for the others"), made->name() + QLatin1String(" / ") + kept(QString()));
    }
    kept(QStringLiteral("localhost"));
    const auto again = collab::net::DeviceIdentity::loadOrCreate(dir, keys, &why);
    check(again && again->name() == own && kept(QString()) == own && again->deviceId() == id, QStringLiteral("a device that was \"localhost\" is \"Android Device\" now, and the same device as before"),
          (again ? again->name() : why) + QLatin1String(" / ") + kept(QString()));
    kept(QStringLiteral("Tablet in the Kitchen"));
    const auto named = collab::net::DeviceIdentity::loadOrCreate(dir, keys, &why);
    check(named && named->name() == QLatin1String("Tablet in the Kitchen") && named->deviceId() == id, QStringLiteral("... and one with a name keeps it"), named ? named->name() : why);
}

// ================================================================ the code of the tablet in lock files
// Up to 0.113.0 all tablets had the same one, so a tablet took the lock of another one for its own left-over lock and opened the project without a word.
static void locks(const QString &W)
{
    std::printf("== a tablet's own code in lock files\n");
    using namespace syncsafe;
    const QString before = QString::fromLatin1(QCryptographicHash::hash("quillbinder-lock:" + QSysInfo::machineHostName().toUtf8(), QCryptographicHash::Sha256).toHex().left(16));
    check(sharedMachineKey() == before, QStringLiteral("(the code of 0.113.0 is known)"), sharedMachineKey() + QLatin1String(" / ") + before);
    check(machineKey().size() == 16 && machineKey() != before, QStringLiteral("a tablet has a code of its own"), machineKey());
    const QDateTime now = QDateTime::currentDateTimeUtc(), earlier = now.addDays(-2); // (the test's app was installed a moment ago)
    const auto dead = [](qint64) { return false; };
    const QString file = W + QStringLiteral("/lock");
    const auto lock = [&](const QString &key, const QDateTime &alive) {
        QFile f(file);
        if (f.open(QIODevice::WriteOnly))
            f.write(QStringLiteral("localhost 4711\ndevice=localhost\nkey=%1\ninstance=another-one\nopened=%2\nalive=%2\n").arg(key, alive.toString(Qt::ISODate)).toUtf8());
        f.close();
        return readLock(file);
    };
    const qint64 days = 10 * 24 * 3600;
    check(judge(lock(machineKey(), now), 900, dead) == LockState::LeftOverHere, QStringLiteral("a lock that this tablet left behind does not keep it out"));
    check(judge(lock(before, earlier), 900, dead) == LockState::LeftOverHere && judge(lock(before, earlier), days, dead) == LockState::LeftOverHere,
          QStringLiteral("... nor one that it left behind with 0.113.0, before it got this version"));
    check(judge(lock(before, now), 900, dead) == LockState::OtherDevice, QStringLiteral("a tablet that still has 0.113.0 and has the project open is another device"));
    check(judge(lock(QStringLiteral("0123456789abcdef"), now), 900, dead) == LockState::OtherDevice, QStringLiteral("... and so is one with this version"));
    check(judge(lock(QStringLiteral("0123456789abcdef"), earlier), 900, dead) == LockState::OtherDeviceStale, QStringLiteral("a lock of another tablet that was not renewed is left over"));

    // the list of documents that the other tablet writes in
    const auto marks = [&](const QString &key, const QDateTime &alive) {
        const QString own = W + QStringLiteral("/lock-work-%1.json").arg(key);
        QFile f(own);
        if (f.open(QIODevice::WriteOnly))
            f.write(QJsonDocument(QJsonObject{{QStringLiteral("format"), 1}, {QStringLiteral("device"), QStringLiteral("localhost")}, {QStringLiteral("key"), key},
                                              {QStringLiteral("opened"), alive.toString(Qt::ISODate)}, {QStringLiteral("alive"), alive.toString(Qt::ISODate)},
                                              {QStringLiteral("docs"), QJsonArray{QStringLiteral("doc-1")}}}).toJson());
        f.close();
        const qsizetype n = workmarks::others(file, days).size();
        QFile::remove(own);
        return n;
    };
    QFile::remove(file);
    check(marks(before, now) == 1 && marks(QStringLiteral("0123456789abcdef"), now) == 1, QStringLiteral("what another tablet writes in is known here"));
    check(marks(machineKey(), now) == 0 && marks(before, earlier) == 0, QStringLiteral("... and this tablet's own list is not taken for another's"));

    // the project opens with the window's state of 0.113.0, and a save that 0.113.0 did not finish is finished at once
    QString err;
    auto p = Project::create(W, QStringLiteral("Two Tablets"), &err);
    if (!p || !p->save(&err)) {
        check(false, QStringLiteral("(a project)"), err);
        return;
    }
    const QString index = p->indexPath(), settings = p->settingsDir(), own = p->uiStateFile(), all = settings + QStringLiteral("/ui-%1.json").arg(before);
    p.reset();
    QFile::remove(own);
    {
        QFile f(all);
        if (f.open(QIODevice::WriteOnly))
            f.write("{\"qbTestKey\": \"of 0.113\"}");
    }
    p = Project::open(index, &err);
    check(p && p->uiState.value(QStringLiteral("qbTestKey")).toString() == QLatin1String("of 0.113"), QStringLiteral("a project keeps the look that it had with 0.113.0"), err);
    if (p) {
        p->uiState.insert(QStringLiteral("qbTestKey"), QStringLiteral("own"));
        p->markUiStateDirty();
        p->save(&err);
        p.reset();
    }
    p = Project::open(index, &err);
    check(p && QFile::exists(own) && QFile::exists(all) && p->uiState.value(QStringLiteral("qbTestKey")).toString() == QLatin1String("own"),
          QStringLiteral("... and has a file of its own from then on; the old one stays for a tablet that needs it"), err);
}

// ================================================================ the words in no picture
// Android's flag of the app's window (WindowManager.LayoutParams.FLAG_SECURE); the program sets it on Android's own thread
static bool kept()
{
    const QJniObject activity(QNativeInterface::QAndroidApplication::context());
    const QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
    const QJniObject a = window.callObjectMethod("getAttributes", "()Landroid/view/WindowManager$LayoutParams;");
    return a.isValid() && (a.getField<jint>("flags") & 0x2000) != 0;
}
static bool keptSoon() { return QTest::qWaitFor([] { return kept(); }, 3000); }

// does `fn` with the next window of this name
static void next(const QString &name, const std::function<void(QDialog *)> &fn)
{
    auto *t = new QTimer(qApp);
    t->setInterval(50);
    QObject::connect(t, &QTimer::timeout, t, [t, name, fn] {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (auto *d = qobject_cast<QDialog *>(w); d && d->isVisible() && d->objectName() == name) {
                t->stop();
                t->deleteLater();
                fn(d);
                return;
            }
    });
    t->start();
}

static void pictures(const QString &W)
{
    std::printf("== the words of a recovery sheet in no picture of the screen\n");
    QMainWindow under;
    under.resize(900, 600);
    under.show();
    QTest::qWait(500);
    check(!kept(), QStringLiteral("without the words, the program can be photographed"));
    const auto allowedAgain = [](const QString &after) {
        check(QTest::qWaitFor([] { return !kept(); }, 5000), after + QStringLiteral(": pictures are allowed again"));
    };

    sheetui::Sheet s;
    s.title = QStringLiteral("The Lighthouse");
    s.id = QStringLiteral("K7T2M");
    s.number = QStringLiteral("3F7A-21C0");
    s.words = QStringLiteral("abacus abdomen abdominal abide abiding ability");
    s.date = QStringLiteral("2026-12-30");
    bool first = false, second = false, stays = true;
    next(QStringLiteral("recoverySheet"), [&](QDialog *d) {
        first = keptSoon();
        d->findChild<QPushButton *>(QStringLiteral("sheetNext"))->click();
        QTest::qWait(300);
        second = kept();
        for (int i = 0; i < 8; ++i) { // (longer than the program waits before it takes the flag back)
            QTest::qWait(250);
            stays = stays && kept();
        }
        d->reject();
    });
    sheetui::confirm(&under, s);
    check(first, QStringLiteral("the recovery sheet is in no picture"));
    check(second && stays, QStringLiteral("... nor the page where two of its words are typed, as long as it is open"));
    allowedAgain(QStringLiteral("the sheet is closed"));

    bool typed = false;
    next(QStringLiteral("recoveryWords"), [&](QDialog *d) {
        d->findChild<QPlainTextEdit *>(QStringLiteral("wordsEdit"))->setPlainText(s.words);
        typed = keptSoon();
        d->reject();
    });
    sheetui::askWords(&under, QStringLiteral("Test the Words"), QStringLiteral("Type the words."), s.number, QStringLiteral("Test"), [](const QString &) { return QString(); });
    check(typed, QStringLiteral("the window for the six words is in no picture"));
    allowedAgain(QStringLiteral("the window for the words is closed"));

    // two of them after each other: the first one's end does not uncover the second one
    bool between = true;
    next(QStringLiteral("recoverySheet"), [&](QDialog *d) { d->reject(); });
    sheetui::confirm(&under, s);
    next(QStringLiteral("recoverySheet"), [&](QDialog *d) {
        between = keptSoon();
        for (int i = 0; i < 8; ++i) {
            between = between && kept();
            QTest::qWait(250);
        }
        d->reject();
    });
    sheetui::confirm(&under, s);
    check(between, QStringLiteral("a second sheet right after the first one is in no picture either"));
    allowedAgain(QStringLiteral("both are closed"));

    // Decrypt a Project...: only once it asks for the words
    {
        DecryptCopyDialog d(&under);
        d.show();
        QTest::qWait(1200);
        auto *words = d.findChild<QLineEdit *>(QStringLiteral("decryptWords"));
        check(words && !words->isVisible() && !kept(), QStringLiteral("Decrypt a Project... can be photographed before it asks for words"));
        auto *pages = words ? qobject_cast<QStackedWidget *>(words->parentWidget()->parentWidget()) : nullptr;
        if (pages) {
            for (QWidget *w = pages; w && w != &d; w = w->parentWidget())
                w->show();
            pages->setCurrentWidget(words->parentWidget());
            QTest::qWait(300);
        }
        check(words && words->isVisible() && keptSoon(), QStringLiteral("... and not while they are typed"));
        d.reject();
    }
    allowedAgain(QStringLiteral("Decrypt a Project... is closed"));
    Q_UNUSED(W)
}

int main(int argc, char **argv)
{
    qputenv("QB_TEST_KEYSTORE", "memory");
    QApplication::setOrganizationName(QStringLiteral("QuillbinderTests"));
    QApplication::setApplicationName(QStringLiteral("v0114t"));
    QApplication app(argc, argv);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QTemporaryDir W;
    AppSettings &as = AppSettings::instance();
    as.load();
    theme::apply();
    mobile::installCare();
    names(W.path());
    locks(W.path());
    pictures(W.path());
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
