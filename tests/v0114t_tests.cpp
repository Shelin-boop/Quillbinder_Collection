// SPDX-License-Identifier: GPL-3.0-or-later
// Android 0.114.0, what is the tablet's own (./qb_v0114t_tests /tmp/shots; exit code = number of failed checks):
//   - a tablet without a name of the writer's own is "Android Device", not "localhost", also where an earlier version kept "localhost"; a name that the
//     writer gave stays
//   - the recovery sheet, and every window in which its words are typed, is in no screenshot and not in the list of recent apps (Android's flag for the
//     app's window is on while they are in sight, and off again afterwards; the case A-W11 of the system test looks at the screen itself)
#include "android/Mobile.h"
#include "core/SyncSafety.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/crypto/KeyStore.h"
#include "ui/AppSettings.h"
#include "ui/DecryptCopyDialog.h"
#include "ui/LiveSyncControl.h"
#include "ui/OptionsDialog.h"
#include "ui/RecoverySheet.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QDialog>
#include <QFile>
#include <QJniObject>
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
    for (const char *name : {"Study", "Localhost Tablet", "Android Device", "TB373FU"})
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
    pictures(W.path());
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
