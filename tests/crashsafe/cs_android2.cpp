// The system test for Android, F1 (to-do item 159): seven more cases only a tablet has. Some need the tablet script
// (packaging/android/android-system-test.sh) to act from outside, named by the case's "needs" (cs_android.cpp names K, H
// and T):
//   O  steps from outside: the case writes outside-<n>.txt into its folder, one step a line ("input <arguments>" for
//      Android's input command, "sleep <seconds>", "wake" for the screen and its lock, "crash" for Android's own crash of
//      the app); the script does them in order and answers with outside-<n>.done
//   C  a planned crash: the case writes crash-now ("native <pid>" or "java <pid>") before the app ends by a crash; that
//      end is planned, and the check afterwards (verifyCase, plannedCrashChecks) looks for its one report
// On the desktop build the cases are skipped (a case of Android's own, plat::notOnThisPlatform); they compile there.
#include "cs.h"

#include "../speech_test_model.h"
#include "android/Mobile.h"
#include "core/Addons.h"
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/AsrCheck.h"
#include "core/ReadAloud.h"
#include "core/CrashGuard.h"
#include "core/Paths.h"
#include "core/crypto/KeyStore.h"
#include "import/FileImporter.h"
#include "text/DisplayFormat.h"
#include "ui/AiEngineBar.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/CrashDialogs.h"
#include "ui/Inspector.h"
#include "ui/MainWindow.h"
#include "ui/MediaView.h"
#include "ui/OptionsDialog.h"
#include "ui/PenInput.h"
#include "ui/Profiles.h"
#include "ui/ReadAloudController.h"
#include "ui/ReadAloudPage.h"
#include "ui/SmallInterface.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"
#include "ui/ToolHost.h"
#include "ui/handwriting/HandwritingController.h"
#include "ui/handwriting/HandwritingSettings.h"
#include "ui/handwriting/InkCanvas.h"
#include "ui/handwriting/Recognizer.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMargins>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScreen>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QToolBar>
#include <QTreeView>
#include <QWindow>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <csignal>   // (the planned crash of A-C01, a case of Android's own)
#include <random>

#include <qpa/qwindowsysteminterface.h>

#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>

namespace cs {

using namespace qb;

namespace {

bool onTablet()
{
    return true;
}

// Steps done from outside by the script (need "O"): written into outside-<n>.txt; true when the script answered with
// outside-<n>.done within `waitMs` (the app may stand still meanwhile: Android stops an app that is away)
bool outside(const QStringList &steps, int waitMs)
{
    static int n = 0;
    ++n;
    const QString base = ctx().dir + QStringLiteral("/outside-%1").arg(n);
    // the whole file at once, under its own name only when it is complete (the script reads it every 2 s)
    writeText(base + QStringLiteral(".part"), (steps.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
    QFile::remove(base + QStringLiteral(".txt"));
    QFile::rename(base + QStringLiteral(".part"), base + QStringLiteral(".txt"));
    note(QStringLiteral("outside-%1: %2").arg(n).arg(steps.join(QLatin1String(" | "))));
    if (!onTablet())
        return false;
    return waitFor([base] { return QFileInfo::exists(base + QStringLiteral(".done")); }, waitMs);
}

// 16 kHz mono 16 bit: a tone with noise, pauses between (as cs_sync.cpp's for the speech cases)
void writeToneWav(const QString &file, int seconds)
{
    std::mt19937 r(7);
    std::uniform_real_distribution<float> u(-1.f, 1.f);
    QByteArray pcm;
    pcm.reserve(seconds * 32000);
    for (int i = 0; i < seconds * 16000; ++i) {
        const bool speaking = (i / 16000) % 3 != 2;
        const float v = speaking ? 0.3f * u(r) + 0.3f * std::sin(2 * float(M_PI) * 220.f * float(i) / 16000.f) : 0.002f * u(r);
        char b[2];
        qToLittleEndian(qint16(qBound(-32767, int(v * 32767), 32767)), b);
        pcm.append(b, 2);
    }
    QByteArray h = "RIFF";
    auto u32 = [&h](quint32 v) {
        char b[4];
        qToLittleEndian(v, b);
        h.append(b, 4);
    };
    auto u16 = [&h](quint16 v) {
        char b[2];
        qToLittleEndian(v, b);
        h.append(b, 2);
    };
    u32(quint32(36 + pcm.size()));
    h += "WAVEfmt ";
    u32(16);
    u16(1);
    u16(1);
    u32(16000);
    u32(32000);
    u16(2);
    u16(16);
    h += "data";
    u32(quint32(pcm.size()));
    writeText(file, h + pcm);
}

// seconds of sound in a recording being written (16 kHz mono 16 bit, a 44-byte header; what is still in the file's
// buffer is not counted)
double recordedSeconds(const QString &wav)
{
    const qint64 size = QFileInfo(wav).size();
    return size > 44 ? double(size - 44) / 32000.0 : 0.0;
}

MediaView *shownMediaView(MainWindow *w)
{
    MediaView *view = nullptr;
    for (MediaView *v : w->findChildren<MediaView *>())
        if (v->isVisible())
            view = v;
    return view;
}

// a point of a widget in the screen's physical pixels (Android's input command takes those)
QPoint screenPixels(QWidget *w, const QPointF &local)
{
    const QPoint g = w->mapToGlobal(local.toPoint());
    const qreal dpr = w->devicePixelRatioF();
    return QPoint(qRound(g.x() * dpr), qRound(g.y() * dpr));
}

// Is RecordService (packaging/android/package/src/.../RecordService.java) running, and in the foreground? Android gives an
// app its own services through getRunningServices.
bool recordServiceRunning(bool *foreground)
{
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return false;
    const QJniObject am = context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
                                                   QJniObject::fromString(QStringLiteral("activity")).object<jstring>());
    if (!am.isValid())
        return false;
    const QJniObject list = am.callObjectMethod("getRunningServices", "(I)Ljava/util/List;", jint(100));
    if (!list.isValid())
        return false;
    const int n = list.callMethod<jint>("size");
    for (int i = 0; i < n; ++i) {
        const QJniObject info = list.callObjectMethod("get", "(I)Ljava/lang/Object;", jint(i));
        const QJniObject component = info.getObjectField("service", "Landroid/content/ComponentName;");
        if (!component.isValid())
            continue;
        if (component.callObjectMethod("getClassName", "()Ljava/lang/String;").toString().endsWith(QLatin1String(".RecordService"))) {
            if (foreground)
                *foreground = info.getField<jboolean>("foreground");
            return true;
        }
    }
    return false;
}

// every file of the app that could hold a secret: its private folder (QtKeychain's entries are there) and its data folder
QStringList filesHolding(const QByteArray &secret)
{
    QStringList roots;
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!appData.isEmpty())
        roots << QFileInfo(appData).absolutePath();
    roots << qb::dataDir();
    QStringList found;
    for (const QString &root : roots) {
        QDirIterator it(root, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString f = it.next();
            QFile file(f);
            if (QFileInfo(f).size() > 4 * 1024 * 1024 || !file.open(QIODevice::ReadOnly))
                continue;
            if (file.readAll().contains(secret))
                found << f;
        }
    }
    return found;
}

} // namespace

// (Android 0.106.0, item 346) the same for the platform layer (plat::turnScreen turns the tablet from outside)
bool outsideSteps(const QStringList &steps, int waitMs) { return outside(steps, waitMs); }

// Android's own picture of the whole screen (kept among the run's pictures; an empty one when none came)
QImage screenPicture(const QString &name)
{
    outside({QStringLiteral("screen %1").arg(name)}, 60000);
    const QString file = ctx().dir + QStringLiteral("/screen-%1.png").arg(name);
    const QImage all(file);
    QFile::remove(file);
    return all.convertToFormat(QImage::Format_RGB32);
}

// how much of a part of the window the screen shows as the program draws it (percent): its signs only (letters, pictures, lines), a
// background alone says nothing about the place
int shownAsDrawn(QWidget *part, const QImage &screen)
{
    const QImage own = part->grab().toImage().convertToFormat(QImage::Format_RGB32);
    const QPoint at = plat::droid::onScreen(part, part->mapToGlobal(QPoint(0, 0)));
    QHash<QRgb, int> colors;
    QRgb ground = 0;
    for (int y = 0; y < own.height(); y += 2)
        for (int x = 0; x < own.width(); x += 2)
            if (const QRgb c = own.pixel(x, y); ++colors[c] > colors.value(ground))
                ground = c;
    const auto near = [](QRgb a, QRgb b) { return qAbs(qRed(a) - qRed(b)) < 40 && qAbs(qGreen(a) - qGreen(b)) < 40 && qAbs(qBlue(a) - qBlue(b)) < 40; };
    int signs = 0, same = 0;
    for (int y = 0; y < own.height(); ++y)
        for (int x = 0; x < own.width(); ++x) {
            const QRgb c = own.pixel(x, y);
            if (near(c, ground))
                continue;
            ++signs;
            const QPoint p = at + QPoint(x, y);
            same += screen.rect().contains(p) && near(screen.pixel(p), c) ? 1 : 0;
        }
    return signs ? 100 * same / signs : 0;
}

// ================================================================ A-U01 the small interface's three choices
void caseAU01()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project())
        return;
    const QSize phys = smallui::physicalSize(w->screen() ? w->screen() : QGuiApplication::primaryScreen());
    note(QStringLiteral("the screen: %1 x %2 physical pixels").arg(phys.width()).arg(phys.height()));
    QAction *full = action(w, QStringLiteral("smallChoiceFull"));
    QAction *small = action(w, QStringLiteral("smallChoiceSmall"));
    QAction *automatic = action(w, QStringLiteral("smallChoiceAuto"));
    check(full && small && automatic && full->isCheckable() && small->isCheckable() && automatic->isCheckable(),
          QStringLiteral("View > Small Interface offers Full, Small and Automatic"));
    if (!full || !small || !automatic) {
        dropWindow(w);
        return;
    }
    if (variant() == QLatin1String("restart")) {
        // the second start, in the same app data
        check(w->smallChoice() == smallui::Choice::Small && small->isChecked(), QStringLiteral("after a new start the choice Small is kept"));
        check(w->smallInterface() && w->smallBar() && w->smallBar()->isVisible() && !w->menuBar()->isVisible(),
              QStringLiteral("... and the window starts with the round buttons"));
        shot(w, QStringLiteral("au01-restart-small"));
        automatic->trigger();
        settle(700);
        check(!w->smallInterface() && w->menuBar()->isVisible() && automatic->isChecked(),
              QStringLiteral("Automatic again: the full interface on this screen"));
        finishProject(w);
        dropWindow(w);
        return;
    }
    step(QStringLiteral("the first start: Automatic"));
    check(w->smallChoice() == smallui::Choice::Automatic && automatic->isChecked() && !full->isChecked() && !small->isChecked(),
          QStringLiteral("at the first start Automatic is chosen"));
    const bool fullHd = !smallui::belowFullHd(phys);
    check(w->smallInterface() == !fullHd, QStringLiteral("Automatic follows the screen: %1 x %2 gives the %3 interface")
                                              .arg(phys.width()).arg(phys.height()).arg(fullHd ? QStringLiteral("full") : QStringLiteral("small")));
    if (w->smallInterface()) {
        full->trigger();
        settle(700);
    }
    const bool binderShown = action(w, QStringLiteral("showBinder")) && action(w, QStringLiteral("showBinder"))->isChecked();
    const bool inspectorShown = action(w, QStringLiteral("showInspector")) && action(w, QStringLiteral("showInspector"))->isChecked();
    step(QStringLiteral("Automatic on a smaller screen (1280 x 800 physical pixels), then on this one again"));
    automatic->trigger();
    settle(400);
    w->applySmallRule(QSize(1280, 800));
    settle(700);
    check(w->smallInterface() && w->smallBar()->isVisible(), QStringLiteral("Automatic on 1280 x 800: the small interface"));
    shot(w, QStringLiteral("au01-auto-small"));
    w->applySmallRule(QSize(1920, 1200));
    settle(700);
    check(!w->smallInterface() && w->menuBar()->isVisible(), QStringLiteral("Automatic on 1920 x 1200: the full interface"));
    check(action(w, QStringLiteral("showBinder"))->isChecked() == binderShown && action(w, QStringLiteral("showInspector"))->isChecked() == inspectorShown,
          QStringLiteral("... with the binder and the inspector as they were"));
    step(QStringLiteral("Full and Small, one check mark at a time"));
    small->trigger();
    settle(700);
    check(w->smallInterface() && small->isChecked() && !full->isChecked() && !automatic->isChecked(), QStringLiteral("Small: the small interface, only Small checked"));
    w->applySmallRule(QSize(3840, 2160));
    settle(500);
    check(w->smallInterface(), QStringLiteral("Small stays small on any screen"));
    full->trigger();
    settle(700);
    check(!w->smallInterface() && full->isChecked() && !small->isChecked(), QStringLiteral("Full: the full interface, only Full checked"));
    w->applySmallRule(QSize(1280, 800));
    settle(500);
    check(!w->smallInterface(), QStringLiteral("Full stays full on a small screen"));
    // the round buttons' way back
    small->trigger();
    settle(700);
    if (QAction *back = action(w, QStringLiteral("smallToFull")))
        back->trigger();
    settle(700);
    check(!w->smallInterface() && w->smallChoice() == smallui::Choice::Full && full->isChecked(),
          QStringLiteral("the menu button's \"Switch to the Full Interface\" chooses Full"));
    step(QStringLiteral("Small chosen, then a new start"));
    small->trigger();
    settle(700);
    QSettings().sync();
    check(QSettings().value(QLatin1String(smallui::kKeyChoice)).toString() == QLatin1String("small"), QStringLiteral("the choice is kept in the settings"));
    nextStart(QStringLiteral("restart"));
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-E01 a passphrase in the Android Keystore
void caseAE01()
{
    // the system's own store (not the tests' store in memory)
    qunsetenv("QB_TEST_KEYSTORE");
    crypto::KeyStore &store = crypto::KeyStore::system();
    const QString entry = crypto::KeyStore::passphraseEntry(QStringLiteral("A0E01A0E01A0E01A0E01A0E01A0E01A0E01A0E01"));
    const QByteArray secret = "harbor lamp seven four one one, A-E01";
    QString error;
    if (variant() == QLatin1String("second")) {
        QByteArray back;
        const crypto::KeyStore::Status s = store.read(entry, &back, &error);
        check(s == crypto::KeyStore::Status::Ok && back == secret, QStringLiteral("after the app was ended and started again the passphrase is read back"), error);
        check(store.name().contains(QLatin1String("Android Keystore")), QStringLiteral("... from the Android Keystore"), store.name());
        check(filesHolding(secret).isEmpty(), QStringLiteral("no file of the app holds it as plain text"), filesHolding(secret).join(QLatin1String(", ")));
        check(store.remove(entry, &error) == crypto::KeyStore::Status::Ok, QStringLiteral("it is removed"), error);
        check(store.read(entry, &back, &error) == crypto::KeyStore::Status::NotFound, QStringLiteral("... and is gone"), error);
        return;
    }
    step(QStringLiteral("a key's passphrase into the system's key store"));
    note(QStringLiteral("the store: %1").arg(store.name()));
    check(store.name().contains(QLatin1String("Android Keystore")), QStringLiteral("the system's key store is the Android Keystore"), store.name());
    check(store.write(entry, secret, &error) == crypto::KeyStore::Status::Ok, QStringLiteral("the passphrase is kept"), error);
    check(store.name().contains(QLatin1String("Android Keystore")), QStringLiteral("... by the Keystore itself (not the program's own wallet)"), store.name());
    QByteArray back;
    check(store.read(entry, &back, &error) == crypto::KeyStore::Status::Ok && back == secret, QStringLiteral("it is read back"), error);
    const QStringList plain = filesHolding(secret);
    check(plain.isEmpty(), QStringLiteral("no file of the app holds it as plain text"), plain.join(QLatin1String(", ")));
    check(store.read(crypto::KeyStore::passphraseEntry(QStringLiteral("0000000000000000000000000000000000000000")), &back, &error)
              == crypto::KeyStore::Status::NotFound,
          QStringLiteral("an entry never written is \"not found\""), error);
    nextStart(QStringLiteral("second"));
}

// ================================================================ A-M01 a sound file played on the tablet
void caseAM01()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    Project *p = w ? w->project() : nullptr;
    if (!p)
        return;
    const QString sound = ctx().sourceDir + QStringLiteral("/tests/media/tone.mp3");
    check(QFileInfo::exists(sound), QStringLiteral("(the test's sound file is on the tablet)"), sound);
    QStringList warnings;
    BinderItem *item = importer::importMedia(p, sound, p->research(), -1, &warnings);
    check(item != nullptr, QStringLiteral("File > Import: the sound file goes into Research"), warnings.join(QLatin1String("; ")));
    if (!item) {
        finishProject(w);
        return;
    }
    selectItems(w, {item});
    settle(800);
    MediaView *v = shownMediaView(w);
    check(v && v->isPlayer(), QStringLiteral("it is shown with the player"));
    if (!v) {
        finishProject(w);
        return;
    }
    waitFor([v] { return v->isPlayable() && v->duration() > 0; }, 15000);
    check(v->isPlayable() && v->duration() > 5000, QStringLiteral("the player read the sound (about 10 s)"),
          QStringLiteral("%1 ms; %2").arg(v->duration()).arg(v->playerError()));
    shot(w, QStringLiteral("am01-player"));
    if (QAction *rewind = action(w, QStringLiteral("mediaPauseRewind")); rewind && rewind->isChecked())
        rewind->trigger();   // a pause keeps the place
    step(QStringLiteral("Navigate > Media > Play / Pause"));
    QAction *playPause = action(w, QStringLiteral("mediaPlayPause"));
    check(playPause && playPause->isEnabled(), QStringLiteral("Play / Pause can act"));
    if (playPause)
        playPause->trigger();
    const bool moved = waitFor([v] { return v->position() > 1500; }, 15000);
    check(moved && v->isPlaying(), QStringLiteral("it plays: the place moves on"),
          QStringLiteral("at %1 ms; %2").arg(v->position()).arg(v->playerError()));
    shot(w, QStringLiteral("am01-playing"));
    if (playPause)
        playPause->trigger();
    settle(400);
    const qint64 at = v->position();
    settle(1500);
    check(!v->isPlaying() && std::llabs(v->position() - at) < 300, QStringLiteral("Pause: the place stands still"),
          QStringLiteral("%1 ms, then %2 ms").arg(at).arg(v->position()));
    if (playPause)
        playPause->trigger();
    check(waitFor([v, at] { return v->position() > at + 800; }, 10000), QStringLiteral("Play again: it goes on from there"),
          QStringLiteral("%1 ms, then %2 ms").arg(at).arg(v->position()));
    if (QAction *stop = action(w, QStringLiteral("mediaStop")))
        stop->trigger();
    settle(500);
    check(!v->isPlaying(), QStringLiteral("Stop ends the playing"));
    check(v->playerError().isEmpty(), QStringLiteral("no error of the player"), v->playerError());
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-R01 Read Aloud on a tablet without the engine
void caseAR01()
{
    // (F1) the reading itself needs the AI engine and a model on the tablet's processor: item 162 (F2) brings both to
    // the emulator; this case checks the way to them
    readaloud::Settings rs = readaloud::Config::instance().get();
    rs.barShown = true;
    readaloud::Config::instance().set(rs);
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project())
        return;
    readaloud::Controller *ctl = w->readAloud();
    TextEditor *ed = showDoc(w, textItems(w->project()).value(3));
    check(ctl && ed, QStringLiteral("(Read Aloud and a text)"));
    if (!ctl || !ed) {
        finishProject(w);
        return;
    }
    const bool engine = ai::Engine::instance().isInstalled();
    note(QStringLiteral("the AI engine is %1 on this tablet").arg(engine ? QStringLiteral("installed") : QStringLiteral("not installed")));
    int pages = 0;
    bool cpuOffered = false, onlyCpu = true;
    QString devices, said;
    auto onPage = [&](OptionsDialog *d) {
        settle(400);
        auto *page = d->findChild<readaloud::ReadAloudPage *>(QStringLiteral("readAloudPage"));
        if (page && page->isVisible())
            ++pages;
        if (auto *box = page ? page->findChild<QComboBox *>(QStringLiteral("raDevice")) : nullptr) {
            for (int i = 0; i < box->count(); ++i) {
                const QString key = box->itemData(i).toString();
                devices += (devices.isEmpty() ? QString() : QStringLiteral(", ")) + box->itemText(i);
                cpuOffered = cpuOffered || key == QLatin1String("cpu");
                onlyCpu = onlyCpu && (key == QLatin1String("auto") || key == QLatin1String("cpu"));
            }
        }
        // 0.114.0: the engine is a fixed part, without a button that installs it: a line says what is wrong with it and what helps
        if (auto *line = page ? page->findChild<QLabel *>(QStringLiteral("aiEngineState")) : nullptr; line && line->isVisible())
            said = line->text();
        shot(d, QStringLiteral("ar01-page-%1").arg(pages));
        d->reject();
    };
    step(QStringLiteral("Play on the toolbar, the first time"));
    {
        ScopedWaiter waiter(OptionsDialog::staticMetaObject.className());
        withModal<OptionsDialog>(400, onPage, 100, waiter.alive);
        ctl->playAction()->trigger();
        settle(600);
    }
    check(pages == 1, QStringLiteral("the first Play opens File > Options > Read Aloud"));
    check(cpuOffered, QStringLiteral("the device list offers the processor (CPU)"), devices);
    check(onlyCpu || engine, QStringLiteral("... and no graphics card (none without the engine)"), devices);
    check(engine || said.contains(QLatin1String("AI engine is missing")), QStringLiteral("the page says that the engine is missing"), said);
    step(QStringLiteral("Play again, still without the engine"));
    if (!engine) {
        ScopedWaiter waiter(OptionsDialog::staticMetaObject.className());
        withModal<OptionsDialog>(400, onPage, 100, waiter.alive);
        ctl->playAction()->trigger();
        settle(600);
        check(pages == 2, QStringLiteral("without the engine every Play leads to the page"));
        check(said.contains(QLatin1String("Repair Parts")), QStringLiteral("... and it says what helps: Repair Parts"), said);
    }
    check(ctl->session().state() == readaloud::Session::Idle && ed->readingLength() == 0, QStringLiteral("nothing is read and nothing is marked"));
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-S01 Record only while the screen is off
void caseAS01()
{
    qputenv("QB_SPEECH_FAKE", "1");
    qunsetenv("QB_SPEECH_FAST");   // the recording from a file in real time, as from the microphone
    QObject *tool = speechToolObject();
    check(tool != nullptr, QStringLiteral("(the speech tool is loaded)"));
    if (!tool)
        return;
    const QString id = QStringLiteral("speech-transcription");
    speechtest::installCatalogModel();
    toolhost::host().setSetting(id, QStringLiteral("deleteRecording"), false);
    const QString source = ctx().work + QStringLiteral("/long.wav");
    writeToneWav(source, 60);
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project())
        return;
    bool away = false;
    QObject::connect(qApp, &QGuiApplication::applicationStateChanged, qApp, [&away](Qt::ApplicationState st) {
        if (st == Qt::ApplicationSuspended || st == Qt::ApplicationHidden)
            away = true;
    });
    step(QStringLiteral("Record only (the sound of a 60 s file, in real time)"));
    bool started = false;
    QMetaObject::invokeMethod(tool, "startRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, source));
    QString text;
    QMetaObject::invokeMethod(tool, "recordingFile", Qt::DirectConnection, Q_RETURN_ARG(QString, text));
    QString lastError;
    QMetaObject::invokeMethod(tool, "lastError", Qt::DirectConnection, Q_RETURN_ARG(QString, lastError));
    check(started, QStringLiteral("the recording starts"), lastError);
    if (!started) {
        finishProject(w);
        return;
    }
    QElapsedTimer clock;
    clock.start();
    const QString wav = text.left(text.size() - 4) + QStringLiteral(".wav");
    settle(3000);
    bool foreground = false;
    const bool service = recordServiceRunning(&foreground);
    check(service && foreground, QStringLiteral("the recording service runs in the foreground (its notification)"));
    note(QStringLiteral("before the screen goes off: %1 s recorded in %2 s").arg(recordedSeconds(wav), 0, 'f', 1).arg(clock.elapsed() / 1000.0, 0, 'f', 1));
    step(QStringLiteral("the screen off for 15 s, then on again (from outside)"));
    const bool done = outside({QStringLiteral("input keyevent 223"), QStringLiteral("sleep 15"), QStringLiteral("wake")}, 90000);
    check(done, QStringLiteral("(the script switched the screen off and on again)"));
    settle(1500);
    const double elapsed = clock.elapsed() / 1000.0;
    const double recorded = recordedSeconds(wav);
    check(away, QStringLiteral("Android put the app away while the screen was off"));
    check(recorded >= elapsed - 3.0, QStringLiteral("the recording went on while the screen was off"),
          QStringLiteral("%1 s recorded in %2 s").arg(recorded, 0, 'f', 1).arg(elapsed, 0, 'f', 1));
    shot(w, QStringLiteral("as01-back"));
    QMetaObject::invokeMethod(tool, "stopRecording", Qt::DirectConnection);
    bool recording = true;
    waitFor([tool, &recording] {
        QMetaObject::invokeMethod(tool, "isRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, recording));
        return !recording;
    }, 15000);
    settle(1000);
    const double total = clock.elapsed() / 1000.0;
    check(!recording && recordedSeconds(wav) >= total - 4.0, QStringLiteral("Stop: the recording keeps every second"),
          QStringLiteral("%1 s in %2 s").arg(recordedSeconds(wav), 0, 'f', 1).arg(total, 0, 'f', 1));
    check(waitFor([] { return !recordServiceRunning(nullptr); }, 10000), QStringLiteral("the service ends with the recording"));
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-H02 the tablet's pen (Android's stylus events)
void caseAH02()
{
    static handwriting::FakeRecognizer fake;
    fake.setLines({QStringLiteral("hello world")});
    handwriting::Recognizer::setCurrent(&fake);
    QSettings().remove(QStringLiteral("handwriting"));
    handwriting::HandwritingConfig::instance().reload();
    {
        // a line waits a minute before it is read: the ink stays for the checks
        handwriting::HandwritingSettings s = handwriting::HandwritingConfig::instance().get();
        s.pauseMs = 60000;
        s.stayMs = 60000;
        s.fadeMs = 400;
        handwriting::HandwritingConfig::instance().set(s);
    }
    PenInput::instance().reset();
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project())
        return;
    TextEditor *ed = showDoc(w, textItems(w->project()).value(3));
    handwriting::HandwritingController *hw = w->handwriting();
    check(ed && hw, QStringLiteral("(a text and the handwriting parts)"));
    if (!ed || !hw) {
        finishProject(w);
        return;
    }
    if (QAction *show = action(w, QStringLiteral("showHandwritingButton")))
        show->setChecked(true);
    handwriting::InkCanvas *canvas = hw->canvas();
    step(QStringLiteral("the pad in the inspector: a stroke of the pen"));
    hw->setMode(handwriting::Mode::Inspector);
    settle(600);
    check(canvas->isVisible(), QStringLiteral("(the pad is shown)"));
    const QRect pad = canvas->rect();
    const QPoint a = screenPixels(canvas, QPointF(pad.left() + pad.width() * 0.15, pad.top() + pad.height() * 0.4));
    const QPoint b = screenPixels(canvas, QPointF(pad.left() + pad.width() * 0.85, pad.top() + pad.height() * 0.45));
    const bool penDone = outside({QStringLiteral("input stylus swipe %1 %2 %3 %4 600").arg(a.x()).arg(a.y()).arg(b.x()).arg(b.y())}, 60000);
    check(penDone, QStringLiteral("(the script drew with Android's stylus)"));
    settle(800);
    check(canvas->strokeCount() == 1 && canvas->pendingLines() == 1, QStringLiteral("the pen's stroke is ink, one line waits"),
          QStringLiteral("%1 stroke(s), %2 line(s)").arg(canvas->strokeCount()).arg(canvas->pendingLines()));
    check(PenInput::instance().inUse(30000), QStringLiteral("the program knew the pen (Android's stylus events)"));
    shot(w, QStringLiteral("ah02-pad"));
    canvas->clearInk();
    step(QStringLiteral("over the text: the pen writes, a finger scrolls"));
    QString lines;
    for (int i = 0; i < 200; ++i)
        lines += QStringLiteral("Line %1 of the harbor log, written to be scrolled.\n").arg(i + 1);
    ed->setPlainText(lines);
    hw->setMode(handwriting::Mode::Editor);
    settle(600);
    QScrollBar *bar = handwriting::InkCanvas::scrollBarFor(ed);
    if (bar)
        bar->setValue(0);
    settle(300);
    const QRect area = canvas->rect();
    const QPoint p1 = screenPixels(canvas, QPointF(area.left() + area.width() * 0.2, area.top() + area.height() * 0.3));
    const QPoint p2 = screenPixels(canvas, QPointF(area.left() + area.width() * 0.6, area.top() + area.height() * 0.32));
    const QPoint f1 = screenPixels(canvas, QPointF(area.left() + area.width() * 0.5, area.top() + area.height() * 0.8));
    const QPoint f2 = screenPixels(canvas, QPointF(area.left() + area.width() * 0.5, area.top() + area.height() * 0.3));
    const bool both = outside({QStringLiteral("input stylus swipe %1 %2 %3 %4 600").arg(p1.x()).arg(p1.y()).arg(p2.x()).arg(p2.y()),
                               QStringLiteral("input touchscreen swipe %1 %2 %3 %4 400").arg(f1.x()).arg(f1.y()).arg(f2.x()).arg(f2.y())},
                              60000);
    check(both, QStringLiteral("(the script drew with the stylus, then swiped with a finger)"));
    settle(800);
    check(canvas->strokeCount() == 1, QStringLiteral("the pen's stroke over the text is ink, the finger's is not"),
          QStringLiteral("%1 stroke(s)").arg(canvas->strokeCount()));
    check(bar && bar->value() > 0, QStringLiteral("the finger scrolled the text"), QString::number(bar ? bar->value() : -1));
    shot(w, QStringLiteral("ah02-editor"));
    canvas->clearInk();
    hw->setMode(handwriting::Mode::Off);
    handwriting::Recognizer::setCurrent(nullptr);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-C01 a crash, and its report at the next start
void caseAC01()
{
    const bool java = variant() == QLatin1String("java");
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project())
        return;
    TextEditor *e = showDoc(w, itemByTitle(w->project(), QStringLiteral("Scene 3")));
    if (e)
        keysInto(e, QStringLiteral(" A few words before the end."));
    if (!onTablet()) {
        note(QStringLiteral("(a planned crash only on the tablet)"));
        finishProject(w);
        dropWindow(w);
        return;
    }
    if (!java)
        nextStart(QStringLiteral("java"), false);   // the second kind: a crash in Android's part of the app (Java)
    const QByteArray pid = QByteArray::number(QCoreApplication::applicationPid());
    writeText(ctx().dir + QStringLiteral("/crash-now"), (java ? QByteArray("java ") : QByteArray("native ")) + pid);
    if (java) {
        step(QStringLiteral("the planned crash: Android's own crash of the app (am crash)"));
        outside({QStringLiteral("crash")}, 60000);
        settle(10000);
    } else {
        step(QStringLiteral("the planned crash: a fault in the program's code (SIGSEGV)"));
        settle(300);
        std::raise(SIGSEGV);
        settle(3000);
    }
    check(false, QStringLiteral("the planned crash ended the app"));
    finishProject(w);
    dropWindow(w);
}

// The check afterwards of a case that ended by a planned crash (crash-now in its folder): the next start of the app.
// plannedCrashStart() comes first: the crash guard looks at Android's record of the app's last ends when it is installed,
// as at the program's start, and writes a report for a crash no report of its own names.
void plannedCrashStart(const QString &caseDir)
{
    if (QFileInfo::exists(caseDir + QStringLiteral("/crash-now")))
        crash::install();
}

void plannedCrashChecks(const QString &caseDir, QStringList *crashes)
{
    const QString marker = caseDir + QStringLiteral("/crash-now");
    if (!QFileInfo::exists(marker))
        return;
    const QStringList parts = readText(marker).trimmed().split(QLatin1Char(' '));
    const bool java = parts.value(0) == QLatin1String("java");
    const QString pid = parts.value(1);
    QStringList mine;
    for (const QString &r : std::as_const(*crashes))
        if (!pid.isEmpty() && QFileInfo(r).fileName().endsWith(QLatin1Char('-') + pid + QStringLiteral(".txt")))
            mine << r;
    note(QStringLiteral("the planned crash: %1, process %2").arg(java ? QStringLiteral("Java") : QStringLiteral("native")).arg(pid));
    check(mine.size() == 1,
          java ? QStringLiteral("the next start wrote one report of the crash, from Android's record of the end")
               : QStringLiteral("the crash left one report (the program's own; Android's record of the same end adds none)"),
          mine.join(QLatin1String(", ")));
    if (!mine.isEmpty()) {
        const QString text = readText(mine.first());
        if (java)
            check(text.contains(QLatin1String("Signal: 4 JAVA")) && text.contains(QLatin1String("this is the version of the next start")),
                  QStringLiteral("... it names a crash in Android's part of the app"), text.left(300));
        else
            check(text.contains(QLatin1String("SIGSEGV")) && text.contains(QLatin1String("planned crash")) && text.contains(QLatin1String("== Backtrace")),
                  QStringLiteral("... it names the signal, the recent actions and the calls"), text.left(300));
        CrashReportsDialog dialog;
        dialog.select(mine.first());
        check(dialog.count() >= 1 && dialog.shownText().contains(QStringLiteral("Process: ") + pid), QStringLiteral("Help > Crash Reports lists it and shows its text"),
              QString::number(dialog.count()));
    }
    for (const QString &r : std::as_const(mine))
        crashes->removeAll(r);
}

// ================================================================ A-W01 the window: clear of Android's bars, full screen, half the width
// (Android 0.106.0, item 346; 258 on Android) Android 15 and later draw an app that targets API 35 or later under the status and
// navigation bars. The program's menus, toolbars and bottom line stay clear of them (checked against Android's own numbers, read
// by tests/android/java/TestWindow.java); View > Full Screen hides the bars and fills the screen, and leaving it brings them back;
// the full interface fits in half the tablet's width (split screen and free windows give an app any size on Android 16 tablets:
// the display made half as wide from outside, "size WxH").
namespace {
struct WinFacts {
    bool ok = false;
    QMargins shown, all;   // the bars' insets in the screen's pixels: those shown now, and all of them
    QRect decor;           // the activity's window
    QRect qt;              // Qt's view of the main window on the screen
    int api = 0;
    QString raw;
};

WinFacts windowFacts()
{
    WinFacts f;
    const QJniObject activity(QNativeInterface::QAndroidApplication::context());
    f.raw = QJniObject::callStaticObjectMethod("io/github/shelin_boop/quillbinder/TestWindow", "facts",
                                               "(Landroid/app/Activity;)Ljava/lang/String;", activity.object())
                .toString();
    const QStringList p = f.raw.split(QLatin1Char(' '));
    if (f.raw.startsWith(QLatin1String("error")) || p.size() < 18)
        return f;
    QList<int> n;
    for (int i = 0; i < 17; ++i)
        n << p.at(i).toInt();
    f.shown = QMargins(n[0], n[1], n[2], n[3]);
    f.all = QMargins(n[4], n[5], n[6], n[7]);
    f.decor = QRect(n[10], n[11], n[8], n[9]);
    f.qt = QRect(n[12], n[13], n[14], n[15]);
    f.api = n[16];
    f.ok = f.decor.width() > 0 && f.qt.width() > 0;
    return f;
}

// the widgets of the window outside `safe` (screen pixels): every shown menu bar, toolbar, button, field and label of the main
// window, by its object name or class
QStringList outsideOf(MainWindow *w, const QRect &qtView, const QRect &safe)
{
    QStringList out;
    const qreal dpr = w->devicePixelRatioF();
    const auto parts = w->findChildren<QWidget *>();
    for (QWidget *c : parts) {
        if (!c->isVisible() || c->window() != w || c->width() <= 0 || c->height() <= 0)
            continue;
        if (!qobject_cast<QMenuBar *>(c) && !qobject_cast<QToolBar *>(c) && !qobject_cast<QAbstractButton *>(c)
            && !qobject_cast<QLabel *>(c) && !qobject_cast<QComboBox *>(c) && !qobject_cast<QLineEdit *>(c))
            continue;
        const QPoint at = c->mapTo(w, QPoint(0, 0));
        const QRect r(qtView.x() + qRound(at.x() * dpr), qtView.y() + qRound(at.y() * dpr), qRound(c->width() * dpr), qRound(c->height() * dpr));
        if (!safe.adjusted(-1, -1, 1, 1).contains(r)) {
            const QString name = c->objectName().isEmpty() ? QString::fromLatin1(c->metaObject()->className()) : c->objectName();
            out << QStringLiteral("%1 (%2,%3 %4x%5)").arg(name).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
        }
    }
    return out;
}
} // namespace

void caseAW01()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project())
        return;
    settle(800);
    WinFacts f = windowFacts();
    note(QStringLiteral("Android's numbers: %1").arg(f.raw));
    check(f.ok, QStringLiteral("Android names its bars, the window and Qt's view of it"), f.raw);
    if (!f.ok) {
        dropWindow(w);
        return;
    }
    step(QStringLiteral("the window as it starts: the bars shown (API %1)").arg(f.api));
    check(f.all.top() > 0 && f.all.bottom() + f.all.left() + f.all.right() > 0,
          QStringLiteral("Android has a status bar and a navigation bar (%1 px at the top, %2 px at the bottom)").arg(f.all.top()).arg(f.all.bottom()));
    const QRect safe = f.decor.marginsRemoved(f.shown);
    QStringList bad = outsideOf(w, f.qt, safe);
    check(bad.isEmpty(), QStringLiteral("the menus, toolbars and bottom line stay clear of Android's bars (the free area %1,%2 %3x%4)")
                             .arg(safe.x()).arg(safe.y()).arg(safe.width()).arg(safe.height()),
          bad.mid(0, 12).join(QLatin1String("; ")));
    check(w->menuBar()->isVisible(), QStringLiteral("the menu bar is shown"));
    shot(w, QStringLiteral("aw01-bars"));

    step(QStringLiteral("View > Full Screen hides the bars (258)"));
    QAction *fs = action(w, QStringLiteral("fullScreen"));
    check(fs && fs->isEnabled(), QStringLiteral("View > Full Screen is there"));
    if (fs) {
        fs->trigger();
        waitFor([&f] { f = windowFacts(); return f.ok && f.shown.top() == 0 && f.shown.bottom() == 0; }, 5000);
        settle(800);
        f = windowFacts();
        note(QStringLiteral("in full screen: %1").arg(f.raw));
        check(w->isFullScreen(), QStringLiteral("the window is in full screen"));
        check(f.ok && f.shown == QMargins(), QStringLiteral("Android's status and navigation bars are hidden"), f.raw);
        check(f.ok && qAbs(f.qt.width() - f.decor.width()) <= 2 && qAbs(f.qt.height() - f.decor.height()) <= 2
                  && qAbs(f.qt.y() - f.decor.y()) <= 2,
              QStringLiteral("the program fills the whole screen (%1 x %2 of %3 x %4)").arg(f.qt.width()).arg(f.qt.height())
                  .arg(f.decor.width()).arg(f.decor.height()));
        QWidget *menus = w->findChild<QWidget *>(QStringLiteral("fullScreenMenuButton"));
        check(menus && menus->isVisible(), QStringLiteral("the menus' button is shown in full screen"));
        shot(w, QStringLiteral("aw01-full-screen"));
        fs->trigger();
        waitFor([&f] { f = windowFacts(); return f.ok && f.shown.top() > 0; }, 5000);
        settle(800);
        f = windowFacts();
        check(!w->isFullScreen() && f.ok && f.shown.top() > 0, QStringLiteral("leaving full screen brings the bars back"), f.raw);
        bad = outsideOf(w, f.qt, f.decor.marginsRemoved(f.shown));
        check(bad.isEmpty(), QStringLiteral("... and the program clear of them again"), bad.mid(0, 12).join(QLatin1String("; ")));
    }

    step(QStringLiteral("half the tablet's width, the full interface (346)"));
    QAction *full = action(w, QStringLiteral("smallChoiceFull"));
    QAction *automatic = action(w, QStringLiteral("smallChoiceAuto"));
    if (full)
        full->trigger();
    settle(700);
    const int wide = f.decor.width();
    const int tall = f.decor.height();
    const QSize half(wide / 2, tall);
    const bool sized = outsideSteps({QStringLiteral("size %1x%2").arg(half.width()).arg(half.height())}, 30000)
                       && waitFor([&f, half] { f = windowFacts(); return f.ok && qAbs(f.decor.width() - half.width()) <= 4; }, 8000);
    settle(1500);
    f = windowFacts();
    note(QStringLiteral("at half the width: %1").arg(f.raw));
    check(sized, QStringLiteral("the window is %1 px wide (half of %2)").arg(f.decor.width()).arg(wide), f.raw);
    if (sized) {
        check(!w->smallInterface() && w->menuBar()->isVisible(), QStringLiteral("the full interface (Full chosen)"));
        bad = outsideOf(w, f.qt, f.decor.marginsRemoved(f.shown));
        check(bad.isEmpty(), QStringLiteral("every menu, toolbar button and the bottom line lie inside the window and clear of the bars"),
              bad.mid(0, 12).join(QLatin1String("; ")));
        int widest = 0;
        for (QToolBar *t : w->findChildren<QToolBar *>())
            if (t->isVisible() && t->window() == w)
                widest = qMax(widest, qRound(t->width() * w->devicePixelRatioF()));
        check(widest <= f.decor.width(), QStringLiteral("no toolbar is wider than the window (the widest %1 px)").arg(widest));
        // (Android 0.109.0) a text shown first: the project opens on a folder, whose corkboard stands where the editor would (the full
        // run of 2026-12-19 found the window's first editor hidden, 628 px wide)
        TextEditor *ed = showDoc(w, textItems(w->project()).value(0));
        settle(500);
        check(ed && ed->isVisible() && ed->width() * w->devicePixelRatioF() >= 200,
              QStringLiteral("the editor keeps room to write (%1 px)").arg(ed ? qRound(ed->width() * w->devicePixelRatioF()) : 0));
        shot(w, QStringLiteral("aw01-half-width"));
    }
    outsideSteps({QStringLiteral("size reset")}, 30000);
    waitFor([&f, wide] { f = windowFacts(); return f.ok && qAbs(f.decor.width() - wide) <= 4; }, 8000);
    settle(1000);
    check(f.ok && qAbs(f.decor.width() - wide) <= 4, QStringLiteral("the tablet's full width again (%1 px)").arg(f.decor.width()));
    if (automatic)
        automatic->trigger();
    settle(500);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-W02 the on-screen keyboard and the panes (a tablet of 2 pixels a unit)
// (Android 0.109.2) reported on 2026-12-22: binder, editor and inspector beside each other turned into the arrangement of an upright
// window by itself, and View > Layout > Wide window changed nothing any more. The tablets of the tests had one pixel a unit and no
// on-screen keyboard. Here the tablet has a real one's numbers (2,560 x 1,600 pixels, 1,280 x 800 units) and Android's own
// on-screen keyboard opens and closes, by the program and by Android's Back key.
namespace {
QString paneFacts(MainWindow *w)
{
    QInputMethod *im = QGuiApplication::inputMethod();
    const QRectF k = im->keyboardRectangle();
    return QStringLiteral("window %1x%2, %3 pixels a unit, keyboard %4 (%5x%6 at %7), arranged %8")
        .arg(w->width()).arg(w->height()).arg(w->devicePixelRatioF()).arg(im->isVisible() ? QStringLiteral("open") : QStringLiteral("closed"))
        .arg(k.width()).arg(k.height()).arg(k.y()).arg(w->isUpright() ? QStringLiteral("upright") : QStringLiteral("wide"));
}

// the panes as the writer sees them: "BEI" (left to right) when all three stand beside each other, "rows" otherwise
QString panesSeen(MainWindow *w)
{
    QWidget *panes[3] = {w->findChild<BinderPanel *>(), w->findChild<QWidget *>(QStringLiteral("editorArea")), w->findChild<Inspector *>()};
    QList<QPair<int, QChar>> v;
    int top = 0;
    for (int i = 0; i < 3; ++i) {
        if (!panes[i] || !panes[i]->isVisible())
            return QStringLiteral("a pane is hidden");
        const QPoint at = panes[i]->mapTo(w, QPoint(0, 0));
        if (i == 0)
            top = at.y();
        else if (qAbs(at.y() - top) > 60)
            return QStringLiteral("rows");
        v << qMakePair(at.x(), QStringLiteral("BEI").at(i));
    }
    std::sort(v.begin(), v.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
    return QString(v[0].second) + v[1].second + v[2].second;
}

// the on-screen keyboard opened for the text, as a tap into it does on a tablet without a keyboard; the changes of the window noted
void fingerAt(QWidget *w, const QPoint &local, int restMs = 90); // (below)

} // namespace

// The emulated tablet has a keyboard of its own (qwerty), and beside a real keyboard the program does not ask for the on-screen
// one: here it is told what Android says on a tablet without a keyboard.
void noKeyboardAttached(bool none)
{
    if (none)
        mobile::setKeyboardStateSource([] {
            mobile::KeyboardState k;
            k.known = true;
            k.keyboard = 1; // (no keys)
            k.hidden = 2;
            return k;
        });
    else
        mobile::setKeyboardStateSource({});
    mobile::followKeyboard();
}

namespace {
bool openKeyboard(MainWindow *w, TextEditor *e)
{
    // (a tap on the page, as everybody opens it)
    const auto there = [] { return QGuiApplication::inputMethod()->isVisible() && QGuiApplication::inputMethod()->keyboardRectangle().height() > 100; };
    bool open = false;
    for (int i = 0; i < 3 && !open; ++i) {
        fingerAt(e->viewport(), QPoint(e->viewport()->width() / 2, qMin(60, e->viewport()->height() / 2)));
        open = waitFor(there, 6000);
    }
    settle(2500);
    note(QStringLiteral("the keyboard opened: %1").arg(paneFacts(w)));
    return open;
}

// Android's Back key closes the keyboard; with none open it would put the program away
void backClosesKeyboard()
{
    if (QGuiApplication::inputMethod()->isVisible())
        outsideSteps({QStringLiteral("input keyevent 4")}, 30000);
    else
        note(QStringLiteral("(no on-screen keyboard is open: Back is not pressed)"));
}

bool closedKeyboard(MainWindow *w, const char *how)
{
    const bool closed = waitFor([] { return !QGuiApplication::inputMethod()->isVisible(); }, 15000);
    settle(2500);
    note(QStringLiteral("the keyboard closed (%1): %2").arg(QLatin1String(how), paneFacts(w)));
    return closed;
}
} // namespace

void caseAW02()
{
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    noKeyboardAttached(true);
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project()) {
        noKeyboardAttached(false);
        return;
    }
    if (QAction *full = action(w, QStringLiteral("smallChoiceFull")))
        full->trigger();
    const bool dense = waitFor([w] { return w->devicePixelRatioF() > 1.9 && w->width() > w->height() && w->width() < 1400; }, 15000);
    settle(1500);
    note(QStringLiteral("at the start: %1").arg(paneFacts(w)));
    check(dense, QStringLiteral("the tablet has 2 pixels a unit and is held wide"), paneFacts(w));
    check(panesSeen(w) == QLatin1String("BEI"), QStringLiteral("binder, editor and inspector stand beside each other"), panesSeen(w));
    TextEditor *e = showDoc(w, textItems(w->project()).value(0));
    if (!dense || !e) {
        outsideSteps({QStringLiteral("ime off")}, 60000);
        noKeyboardAttached(false);
        dropWindow(w);
        return;
    }
    settle(500);
    shot(w, QStringLiteral("aw02-start"));

    step(QStringLiteral("the on-screen keyboard opens in a wide window"));
    check(openKeyboard(w, e), QStringLiteral("Android's on-screen keyboard is open"), paneFacts(w));
    check(!w->isUpright() && panesSeen(w) == QLatin1String("BEI"), QStringLiteral("the three panes stay beside each other"), paneFacts(w));
    shot(w, QStringLiteral("aw02-keyboard"));

    step(QStringLiteral("the profile Shelin's chosen while the keyboard is open"));
    w->switchProfile(profiles::builtInName());
    settle(2000);
    note(QStringLiteral("after the profile: %1").arg(paneFacts(w)));
    check(!w->isUpright() && panesSeen(w) == QLatin1String("BEI"), QStringLiteral("the profile leaves the three panes beside each other"), paneFacts(w));
    shot(w, QStringLiteral("aw02-profile-keyboard"));

    step(QStringLiteral("View > Layout while the keyboard is open"));
    if (QAction *o = action(w, QStringLiteral("layoutOrderIEB")))
        o->trigger();
    settle(800);
    check(panesSeen(w) == QLatin1String("IEB"), QStringLiteral("Inspector, Editor, Binder moves the panes"), panesSeen(w) + QStringLiteral("; ") + paneFacts(w));
    if (QAction *o = action(w, QStringLiteral("layoutOrderBEI")))
        o->trigger();
    settle(800);
    check(panesSeen(w) == QLatin1String("BEI"), QStringLiteral("Binder, Editor, Inspector moves them back"), panesSeen(w) + QStringLiteral("; ") + paneFacts(w));

    step(QStringLiteral("the keyboard closed with Android's Back key"));
    backClosesKeyboard();
    check(closedKeyboard(w, "Back"), QStringLiteral("the keyboard is closed"), paneFacts(w));
    check(!w->isUpright() && panesSeen(w) == QLatin1String("BEI"), QStringLiteral("the three panes stand beside each other"), paneFacts(w));
    shot(w, QStringLiteral("aw02-profile"));
    if (QAction *o = action(w, QStringLiteral("layoutOrderEIB")))
        o->trigger();
    settle(800);
    check(panesSeen(w) == QLatin1String("EIB"), QStringLiteral("View > Layout works after it"), panesSeen(w) + QStringLiteral("; ") + paneFacts(w));
    if (QAction *o = action(w, QStringLiteral("layoutOrderBEI")))
        o->trigger();
    settle(800);

    step(QStringLiteral("open and closed three times, by the program and by Back"));
    for (int i = 0; i < 3; ++i) {
        openKeyboard(w, e);
        if (i == 1)
            backClosesKeyboard();
        else
            QGuiApplication::inputMethod()->hide();
        closedKeyboard(w, i == 1 ? "Back" : "the program");
        check(!w->isUpright() && panesSeen(w) == QLatin1String("BEI"), QStringLiteral("round %1: the panes as before").arg(i + 1), paneFacts(w));
    }

    step(QStringLiteral("the tablet held upright, the keyboard open and closed"));
    outsideSteps({QStringLiteral("rotate 1")}, 30000);
    waitFor([w] { return w->height() > w->width(); }, 10000);
    settle(2000);
    note(QStringLiteral("turned upright: %1").arg(paneFacts(w)));
    check(w->isUpright() && panesSeen(w) == QLatin1String("rows"), QStringLiteral("held upright: the editor above, the binder and the inspector below"), paneFacts(w));
    openKeyboard(w, e);
    check(w->isUpright() && panesSeen(w) == QLatin1String("rows"), QStringLiteral("held upright with the keyboard: the same"), paneFacts(w));
    shot(w, QStringLiteral("aw02-upright-keyboard"));

    step(QStringLiteral("turned wide while the keyboard is open, then the keyboard closed"));
    outsideSteps({QStringLiteral("rotate 0")}, 30000);
    waitFor([w] { return w->width() > 1000; }, 10000);
    settle(2500);
    note(QStringLiteral("turned wide: %1").arg(paneFacts(w)));
    check(!w->isUpright() && panesSeen(w) == QLatin1String("BEI"), QStringLiteral("turned wide with the keyboard: beside each other again"), paneFacts(w));
    backClosesKeyboard();
    QGuiApplication::inputMethod()->hide();
    closedKeyboard(w, "Back");
    check(!w->isUpright() && panesSeen(w) == QLatin1String("BEI"), QStringLiteral("... and after the keyboard closed"), paneFacts(w));

    answerBoxLater(300, QMessageBox::Yes); // (Default keeps fewer backups than Shelin's: the program asks first)
    w->switchProfile(profiles::defaultName());
    settle(800);
    outsideSteps({QStringLiteral("ime off")}, 60000);
    noKeyboardAttached(false);
    settle(1500);
    if (QAction *automatic = action(w, QStringLiteral("smallChoiceAuto")))
        automatic->trigger();
    settle(500);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-W06 Enter on the on-screen keyboard
// (Android 0.109.2) Enter keeps the format of the text (reported on 2026-12-22), and here it comes from Android's own on-screen keyboard:
// such an app may hand it in as a text of one line break, and the text never sees a key. Where the key lies differs from keyboard to
// keyboard: it is looked for at the right edge, from the upper rows down, with a line in a text that shows when it was found.
namespace {
class TypedWatch : public QObject
{
public:
    TypedWatch() { qApp->installEventFilter(this); }
    QStringList came, marked;

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o->isWidgetType() && e->type() == QEvent::InputMethod) {
            const auto *typed = static_cast<QInputMethodEvent *>(e);
            if (const QString t = typed->commitString(); !t.isEmpty())
                came << QStringLiteral("text '%1'").arg(QString(t).replace(QLatin1Char('\n'), QLatin1String("(line break)")));
            // (a word of the text that the keyboard marks as the one being written)
            if (const QString t = typed->preeditString(); !t.isEmpty() && typed->replacementLength() == t.size() && !marked.contains(t))
                marked << t;
        } else if (o->isWidgetType() && e->type() == QEvent::KeyPress) {
            came << QStringLiteral("key %1").arg(static_cast<QKeyEvent *>(e)->key());
        }
        return false;
    }
};

// A place on Android's on-screen keyboard, as parts of its width and height, for a tap from outside. (Qt gives the keyboard in the window's
// pixels. The case first took them for units: every tap went beside the screen, and Enter was "not found".)
// (0.113.0) Its height counts from the screen's lower edge: Android may have moved the window up for a field, and the rectangle's top is the place in the window.
QPoint onKeyboard(MainWindow *w, double x, double y)
{
    const QRectF keys = QGuiApplication::inputMethod()->keyboardRectangle();
    const int left = plat::droid::onScreen(w, w->mapToGlobal((QPointF(keys.left() + keys.width() * x, 0) / w->devicePixelRatioF()).toPoint())).x();
    return QPoint(left, qRound(w->screen()->geometry().height() * w->devicePixelRatioF() - keys.height() * (1 - y)));
}
} // namespace
// a letter or the space, as the emulated tablet's keyboard has them (English, the tablet lying)
QPoint keyFor(MainWindow *w, QChar c)
{
    static const struct { const char *letters; double x, y; } rows[] = {{"qwertyuiop", 0.0445, 0.205}, {"asdfghjkl", 0.0895, 0.407}, {"zxcvbnm", 0.1445, 0.607}};
    for (const auto &row : rows)
        if (const qsizetype i = QLatin1String(row.letters).indexOf(c); i >= 0)
            return onKeyboard(w, row.x + 0.09 * double(i), row.y);
    return onKeyboard(w, 0.5, 0.802);
}
namespace {
constexpr double kEnterX = 0.9275, kEnterY = 0.402, kBackspaceX = 0.95, kBackspaceY = 0.205;

void tapKeyboard(const QList<QPoint> &keys, int ms = 60)
{
    QStringList steps;
    for (const QPoint &p : keys)
        steps << QStringLiteral("input touchscreen swipe %1 %2 %1 %2 %3").arg(p.x()).arg(p.y()).arg(ms);
    outsideSteps(steps, 30000 + 4000 * int(keys.size()));
    settle(900);
}
void typeOnKeyboard(MainWindow *w, const QString &text)
{
    QList<QPoint> keys;
    for (const QChar c : text)
        keys << keyFor(w, c);
    tapKeyboard(keys);
}
} // namespace

void caseAW06()
{
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    noKeyboardAttached(true);
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    TextEditor *e = w && w->project() ? showDoc(w, textItems(w->project()).value(0)) : nullptr;
    if (!e) {
        check(false, QStringLiteral("(a text is open)"));
        noKeyboardAttached(false);
        return;
    }
    settle(1500);
    const Formatting f = w->project()->formatting;
    QTextDocument *d = e->document();
    // the text has this one paragraph, and the cursor stands at its end
    const auto fill = [&](const QString &text, const QString &style = QString()) {
        QTextCursor c(d);
        c.select(QTextCursor::Document);
        c.removeSelectedText();
        if (c.currentList())
            c.currentList()->remove(c.block());
        const QTextCharFormat cf = display::charFormatFor(f, style);
        c.setBlockFormat(display::blockFormatFor(f, style));
        c.setBlockCharFormat(cf);
        c.insertText(text, cf);
        e->setTextCursor(c);
        QGuiApplication::inputMethod()->reset();
        settle(400);
    };
    const auto lines = [&] {
        QStringList l;
        for (QTextBlock b = d->begin(); b.isValid(); b = b.next())
            l << QStringLiteral("'%1' heading %2%3").arg(b.text()).arg(b.blockFormat().headingLevel()).arg(b.textList() ? QStringLiteral(" in a list") : QString());
        return l.join(QLatin1String("; "));
    };
    check(openKeyboard(w, e), QStringLiteral("Android's on-screen keyboard is open"), paneFacts(w));

    step(QStringLiteral("Enter is looked for on the on-screen keyboard"));
    TypedWatch watch;
    QPoint key;
    for (const double y : {kEnterY, 0.35, 0.45, 0.5, 0.55, 0.6, 0.7, 0.8, 0.9}) {
        fill(QStringLiteral("Line"));
        watch.came.clear();
        const QPoint at = onKeyboard(w, kEnterX, y);
        tapKeyboard({at});
        const bool found = d->blockCount() == 2 && d->begin().text() == QLatin1String("Line");
        note(QStringLiteral("a tap at %1,%2 of the keyboard (%3,%4 on the screen): %5%6").arg(kEnterX).arg(y).arg(at.x()).arg(at.y())
                 .arg(watch.came.isEmpty() ? QStringLiteral("nothing") : watch.came.join(QLatin1String(", "))).arg(found ? QStringLiteral(" (Enter)") : QString()));
        if (found) {
            key = at;
            break;
        }
    }
    fact(QStringLiteral("the on-screen keyboard's Enter"), key.isNull() ? QStringLiteral("not found") : watch.came.join(QLatin1String(", ")));
    screenPicture(QStringLiteral("keyboard"));
    check(!key.isNull(), QStringLiteral("(its Enter key was found)"), paneFacts(w));
    if (!key.isNull()) {
        step(QStringLiteral("... after a paragraph, twice; after a heading; in a list"));
        fill(QStringLiteral("Paragraph"));
        const QTextBlockFormat was = d->begin().blockFormat();
        tapKeyboard({key});
        tapKeyboard({key});
        check(d->blockCount() == 3 && d->begin().next().blockFormat() == was && d->lastBlock().blockFormat() == was, QStringLiteral("two Enters after a paragraph add two lines with its format"), lines());
        fill(QStringLiteral("Heading"), QStringLiteral("Heading 1"));
        tapKeyboard({key});
        check(d->blockCount() == 2 && d->begin().blockFormat().headingLevel() == 1 && d->lastBlock().blockFormat().headingLevel() == 0,
              QStringLiteral("after a heading comes body text"), lines());
        fill(QStringLiteral("item"));
        e->toggleList(false);
        settle(300);
        tapKeyboard({key});
        const bool second = d->blockCount() == 2 && d->lastBlock().textList();
        const QString then = lines();
        tapKeyboard({key});
        check(second && d->blockCount() == 2 && d->begin().textList() && !d->lastBlock().textList(), QStringLiteral("Enter adds an item, and on the empty one it ends the list"),
              then + QStringLiteral(" | ") + lines());
    }
    backClosesKeyboard();
    closedKeyboard(w, "Back");
    outsideSteps({QStringLiteral("ime off")}, 60000);
    noKeyboardAttached(false);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-W07 words on the on-screen keyboard
// (Android 0.109.2) A second after a tap into a word Android's keyboard marks it as the one being written, and Qt took it out of the text
// for that time: a save was without it, and it came back without its bold or its comment. v0109c tries it with a stand-in; here a finger
// taps into the text and on the keys of the real keyboard.
void caseAW07()
{
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    noKeyboardAttached(true);
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    BinderItem *item = w && w->project() ? textItems(w->project()).value(0) : nullptr;
    TextEditor *e = item ? showDoc(w, item) : nullptr;
    if (!e) {
        check(false, QStringLiteral("(a text is open)"));
        noKeyboardAttached(false);
        return;
    }
    settle(1500);
    const int home = plat::droid::onScreen(w, w->mapToGlobal(QPoint(0, 0))).y(); // (where the window stands while no keyboard is open)
    QTextDocument *d = e->document();
    const auto select = [&](int from, int to) {
        QTextCursor c(d);
        c.setPosition(from);
        c.setPosition(to, QTextCursor::KeepAnchor);
        e->setTextCursor(c);
    };
    {
        const Formatting f = w->project()->formatting;
        QTextCursor c(d);
        c.select(QTextCursor::Document);
        c.removeSelectedText();
        c.setBlockFormat(display::blockFormatFor(f, QString()));
        c.insertText(QStringLiteral("The word and the remark stand at the start of a paragraph that somebody wrote on another day, with many more "
                                    "words than a finger on the Backspace key takes away in a second and a half, and it ends with a "),
                     display::charFormatFor(f, QString()));
    }
    select(4, 8);
    QTextCharFormat bold;
    bold.setFontWeight(QFont::Bold);
    e->mergeCurrentCharFormat(bold);
    select(17, 23);
    e->addLinkedNote(NoteKind::Comment, QStringLiteral("What the comment says"));
    const int end = d->characterCount() - 1;
    select(end, end);
    // the start of the text: its words with their formats
    const auto start = [&] {
        QString l;
        for (auto it = d->begin().begin(); !it.atEnd() && it.fragment().position() < 24; ++it) {
            const QTextCharFormat f = it.fragment().charFormat();
            l += QStringLiteral("[%1%2%3]").arg(it.fragment().text().left(24 - it.fragment().position()), f.fontWeight() >= QFont::Bold ? QStringLiteral(" bold") : QString(),
                                               f.stringProperty(props::NoteText).isEmpty() ? QString() : QStringLiteral(" comment"));
        }
        return l;
    };
    const auto text = [&] { return d->toPlainText(); };
    const auto noteText = [&](const QString &words) { // a comment with these words is in the text
        for (auto it = d->begin().begin(); !it.atEnd(); ++it)
            if (it.fragment().charFormat().stringProperty(props::NoteText) == words)
                return true;
        return false;
    };
    const auto saved = [&] {
        QString error;
        w->project()->docs()->saveDirty(&error);
        QFile file(w->project()->docs()->textPath(item->id));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    const QString was = start(), all = text();
    QStringList lacking; // (what a save, a shared document or a crash's recovery would have had in between)
    const QMetaObject::Connection looks = QObject::connect(d, &QTextDocument::contentsChanged, [&] {
        if (start() != was && lacking.size() < 5)
            lacking << start();
    });
    check(was.contains(QLatin1String("[word bold]")) && was.contains(QLatin1String("[remark comment]")), QStringLiteral("(the text has a bold word and a comment)"), was);
    check(openKeyboard(w, e), QStringLiteral("Android's on-screen keyboard is open"), paneFacts(w));
    TypedWatch watch;

    const auto tapText = [&](int position) {
        QTextCursor c(d);
        c.setPosition(position);
        fingerAt(e->viewport(), e->cursorRect(c).center());
    };
    const auto unchanged = [&](const char *word, const QString &what) {
        const QByteArray file = saved();
        check(start() == was && text() == all && file.contains(word), what, start() + QLatin1Char(' ') + QString::fromUtf8(file.left(200)));
    };
    const auto intoText = [&] { // a tap on words without a comment: the text has the keyboard (again)
        tapText(50);
        waitFor([&] { return e->hasFocus() && QGuiApplication::inputMethod()->isVisible(); }, 6000);
        settle(500);
    };
    step(QStringLiteral("a tap into the bold word"));
    for (int i = 0; i < 3 && !watch.marked.contains(QLatin1String("word")); ++i) {
        if (i > 0) // (a tap elsewhere first: the keyboard looks at a word when the cursor comes to it)
            intoText();
        tapText(6);
        waitFor([&] { return watch.marked.contains(QLatin1String("word")); }, 5000);
    }
    check(watch.marked.contains(QLatin1String("word")), QStringLiteral("(the keyboard marked the word: that is what this case is about)"), watch.marked.join(QLatin1String(", ")));
    unchanged("word", QStringLiteral("the word is in the text and in the saved file, as it was"));

    // (a tap on a commented word goes to the comment in the inspector: there the keyboard marks the comment's first word)
    step(QStringLiteral("a tap on the commented word: its comment has the keyboard"));
    tapText(20);
    waitFor([&] { return watch.marked.contains(QLatin1String("What")); }, 5000);
    note(QStringLiteral("marked: %1").arg(watch.marked.join(QLatin1String(", "))));
    check(!e->hasFocus(), QStringLiteral("(the comment has the keyboard)"));
    unchanged("remark", QStringLiteral("the commented word is as it was, and so is its comment"));
    check(noteText(QLatin1String("What the comment says")), QStringLiteral("... with all of its words"));

    // (the cursor comes into it without a tap: with the arrow keys, the cursor's handle, a slide along the keyboard's space bar)
    step(QStringLiteral("the cursor comes into the commented word"));
    for (int i = 0; i < 3 && !watch.marked.contains(QLatin1String("remark")); ++i) {
        intoText();
        select(20, 20);
        waitFor([&] { return watch.marked.contains(QLatin1String("remark")); }, 5000);
    }
    check(watch.marked.contains(QLatin1String("remark")) && e->hasFocus(), QStringLiteral("(the keyboard marked the commented word)"), watch.marked.join(QLatin1String(", ")));
    unchanged("remark", QStringLiteral("the commented word is in the text and in the saved file, as it was"));
    screenPicture(QStringLiteral("marked"));

    // (Android 0.109.2) the keyboard lies over the window: the line one writes in was behind it
    const auto keyboardTop = [&] { return plat::droid::keyboardEdge(w); };
    const auto lineOf = [](TextEditor *ed) { return QRect(ed->viewport()->mapToGlobal(ed->cursorRect().topLeft()), ed->cursorRect().size()); };
    const auto lineFacts = [&](TextEditor *ed) {
        const QRect r = lineOf(ed);
        return QStringLiteral("line %1 to %2, keyboard at %3; %4").arg(r.top()).arg(r.bottom()).arg(keyboardTop()).arg(paneFacts(w));
    };
    step(QStringLiteral("a word is written behind the text"));
    // (the keyboard may begin with a capital. And on a busy emulator the finger rests so long on a key now and then that the keyboard gives the digit
    // of that key instead, "her3 now" for "here now": runs 52611733089 and 52638184190. The program has to take over what the keyboard gives)
    const auto same = [](const QString &x, const QString &y) {
        const QString letters = QStringLiteral("qwertyuiop"), digits = QStringLiteral("1234567890");
        bool ok = x.size() == y.size();
        for (qsizetype i = 0; ok && i < x.size(); ++i) {
            const QChar is = x[i].toLower(), meant = y[i].toLower();
            const qsizetype key = letters.indexOf(meant);
            ok = is == meant || (key >= 0 && is == digits[key]);
        }
        return ok;
    };
    select(end, end);
    settle(1500);
    check(e->hasFocus(), QStringLiteral("(the text has the keyboard)"));
    typeOnKeyboard(w, QStringLiteral("house"));
    const QByteArray file = saved();
    check(same(text(), all + QLatin1String("house")), QStringLiteral("every letter is in the text while the keyboard holds the word"), text().mid(end - 20));
    check(QString::fromUtf8(file).contains(QLatin1String("house"), Qt::CaseInsensitive), QStringLiteral("... and in the saved file"), QString::fromUtf8(file.right(200)));
    screenPicture(QStringLiteral("written"));

    step(QStringLiteral("Undo, and another word"));
    e->undo();
    settle(1500);
    const QString undone = text();
    typeOnKeyboard(w, QStringLiteral("tree "));
    check(same(undone, all) && same(text(), all + QLatin1String("tree ")), QStringLiteral("nothing is doubled or lost"), undone.mid(end - 20) + QLatin1String(" | ") + text().mid(end - 20));

    step(QStringLiteral("Backspace: twice, then held"));
    const QPoint back = onKeyboard(w, kBackspaceX, kBackspaceY);
    tapKeyboard({back, back});
    const QString twice = text();
    check(same(twice, all + QLatin1String("tre")), QStringLiteral("two letters are gone"), twice.mid(end - 20));
    tapKeyboard({back}, 1500);
    const QString held = text();
    fact(QStringLiteral("letters a Backspace held for 1.5 s took"), int(twice.size() - held.size()));
    check(twice.startsWith(held) && twice.size() - held.size() >= 5, QStringLiteral("a held Backspace goes on deleting, and only at the end"), held.right(60));

    step(QStringLiteral("a sentence at one go, and Enter"));
    const QString before = text() + (text().endsWith(QLatin1Char(' ')) ? QString() : QStringLiteral(" "));
    if (before != text())
        typeOnKeyboard(w, QStringLiteral(" "));
    typeOnKeyboard(w, QStringLiteral("some more words are here now "));
    check(same(text(), before + QLatin1String("some more words are here now ")), QStringLiteral("every word is there once, in its order"), text().mid(before.size() - 10));
    tapKeyboard({onKeyboard(w, kEnterX, kEnterY)});
    check(d->blockCount() == 2 && d->lastBlock().text().isEmpty(), QStringLiteral("Enter begins a new paragraph"), text().right(40));
    typeOnKeyboard(w, QStringLiteral("a"));
    const QPoint enter = onKeyboard(w, kEnterX, kEnterY);
    tapKeyboard({enter, enter, enter, enter});
    typeOnKeyboard(w, QStringLiteral("so"));
    screenPicture(QStringLiteral("end"));
    check(d->blockCount() == 6 && d->lastBlock().text().size() == 2 && lineOf(e).bottom() < keyboardTop(), QStringLiteral("the line one writes in stays above the keyboard"),
          lineFacts(e) + QLatin1String(" | ") + text().right(20));
    tapKeyboard({enter});

    check(start() == was && lacking.isEmpty(), QStringLiteral("the bold word and the comment were never gone"), start() + QLatin1String(" | ") + lacking.join(QLatin1String(" | ")));
    QObject::disconnect(looks);

    // ---- (0.113.0) a shared document: another device's words come in, and its file is read again. The cursor stood at the end of the text
    // after that, and so did the next letters. v0106b tries the places in the text; here a finger and the real keyboard write.
    const auto otherDevice = [&](const char *from, const char *to) { // it writes, and its file is read here
        (void)saved();
        d->setModified(false); // (as when the device that leads has taken it)
        const int cursorAt = e->textCursor().position(), fromAt = int(text().indexOf(QLatin1String(from)));
        QString then = text();
        then.replace(QLatin1String(from), QLatin1String(to));
        QFile f(w->project()->docs()->textPath(item->id));
        QByteArray file = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        f.close();
        const bool once = file.count(from) == 1;
        file.replace(from, to);
        const bool written = f.open(QIODevice::WriteOnly) && f.write(file) == file.size();
        f.close();
        const bool read = w->project()->docs()->reload(item->id);
        check(once && written && read && text() == then, QStringLiteral("(another device's words are in the text: \"%1\")").arg(QLatin1String(to)),
              QStringLiteral("%1 %2 %3 %4").arg(once).arg(written).arg(read).arg(text().left(200)));
        const int now = cursorAt + (fromAt < cursorAt ? int(qstrlen(to)) - int(qstrlen(from)) : 0);
        check(e->textCursor().position() == now, QStringLiteral("... and the cursor is where it was, in the same word"),
              QStringLiteral("%1, not %2, of %3").arg(e->textCursor().position()).arg(now).arg(text().size()));
        return now;
    };
    const auto windowUp = [&] { return home - plat::droid::onScreen(w, w->mapToGlobal(QPoint(0, 0))).y(); }; // by how many pixels Android has moved it
    const auto stays = [&](const QString &what) {
        check(windowUp() == 0, what, QStringLiteral("the window is %1 pixels higher; the text %2 high; %3").arg(windowUp()).arg(e->height()).arg(lineFacts(e)));
    };
    const auto tapIntoWord = [&](const char *word) { // (from the word beside it, so that its line is in sight)
        const int from = int(text().indexOf(QLatin1String(word)));
        for (int i = 0; i < 3 && !watch.marked.contains(QLatin1String(word)); ++i) {
            select(from - 8, from - 8);
            settle(1500);
            tapText(from + 3);
            waitFor([&] { return watch.marked.contains(QLatin1String(word)); }, 5000);
        }
        settle(500);
        const int at = e->textCursor().position();
        check(watch.marked.contains(QLatin1String(word)) && at > from && at < from + int(qstrlen(word)) && e->hasFocus(),
              QStringLiteral("(a finger has put the cursor into \"%1\", and the keyboard marks it)").arg(QLatin1String(word)),
              QStringLiteral("%1, the word at %2; %3").arg(at).arg(from).arg(watch.marked.join(QLatin1String(", "))));
        stays(QStringLiteral("... and the menus and the toolbars stay on the screen"));
    };
    const auto comesIn = [&](int at, const char *letters, const QString &what) {
        QString then = text();
        then.insert(at, QLatin1String(letters));
        typeOnKeyboard(w, QLatin1String(letters));
        check(same(text(), then), what, text().mid(qMax(0, at - 30), 70) + QLatin1String(" | ") + text().right(30));
    };
    step(QStringLiteral("another device writes in the document while the keyboard marks a word"));
    tapIntoWord("somebody");
    int at = otherDevice("stand at the start", "stand, as another device has it, at the start");
    comesIn(at, "qu", QStringLiteral("... and the next letters go there"));

    step(QStringLiteral("... and in the middle of a word one writes, before it and behind it"));
    (void)otherDevice("of a paragraph", "of the second paragraph");
    at = otherDevice("many more words", "a good many more words");
    comesIn(at, "ick", QStringLiteral("... and the word goes on"));
    check(text().contains(QLatin1String("quick"), Qt::CaseInsensitive), QStringLiteral("... in one piece"), text().left(200));

    step(QStringLiteral("... and while the letters wait for the document that another device has"));
    tapIntoWord("Backspace");
    bool mine = false;
    TextEditor::setLockGate(w->project(), [&mine](const QString &, bool) { return mine; });
    const QString asked = text();
    typeOnKeyboard(w, QStringLiteral("lap"));
    check(text() == asked && TextEditor::holdsKeys(w->project(), item->id), QStringLiteral("the letters wait"), text().mid(qMax(0, e->textCursor().position() - 30), 70));
    at = otherDevice("than a finger", "than the finger of a hand");
    QString given = text();
    given.insert(at, QLatin1String("lap"));
    mine = true;
    TextEditor::lockResult(w->project(), item->id, true);
    settle(300);
    check(same(text(), given), QStringLiteral("... then they go where the finger had put the cursor"), text().mid(qMax(0, at - 30), 70) + QLatin1String(" | ") + text().right(30));
    comesIn(at + 3, "top", QStringLiteral("... and the word goes on there"));
    TextEditor::setLockGate(w->project(), TextEditor::LockGate());
    screenPicture(QStringLiteral("other-device"));
    check(start() == was, QStringLiteral("the bold word and the comment are as they were"), start());

    // ---- the document's notes stand in the lower half of the screen: Android moves the window up for them. In the text it is back in its place
    step(QStringLiteral("the document's notes in the lower half of the screen, and back into the text"));
    auto *insp = w->findChild<Inspector *>();
    if (insp)
        insp->showTab(Inspector::Notes);
    backClosesKeyboard(); // (it lies over them)
    closedKeyboard(w, "Back");
    const auto notesOf = [&](const BinderItem *of) {
        TextEditor *notes = nullptr;
        for (TextEditor *t : insp ? insp->findChildren<TextEditor *>() : QList<TextEditor *>())
            if (t->isNotes() && t->isVisible() && t->item() == of)
                notes = t;
        return notes;
    };
    const auto intoNotes = [&](TextEditor *notes) {
        fingerAt(notes->viewport(), QPoint(notes->viewport()->width() / 2, 16));
        waitFor([&] { return notes->hasFocus() && QGuiApplication::inputMethod()->isVisible(); }, 6000);
        settle(1500);
    };
    TextEditor *notes = notesOf(item);
    if (notes) {
        intoNotes(notes);
        const QRect field(notes->mapToGlobal(QPoint(0, 0)), notes->size());
        check(windowUp() > 0 && windowUp() <= field.top() * w->devicePixelRatioF() && field.bottom() <= keyboardTop(), QStringLiteral("the notes stand above the keyboard"),
              QStringLiteral("the window is %1 pixels higher; notes %2 to %3; keyboard at %4, for the program at %5; %6").arg(windowUp()).arg(field.top()).arg(field.bottom()).arg(keyboardTop())
                  .arg(mobile::keyboardTop(w)).arg(paneFacts(w)));
        typeOnKeyboard(w, QStringLiteral("and"));
        check(notes->toPlainText().contains(QLatin1String("and"), Qt::CaseInsensitive), QStringLiteral("(the notes have the keyboard)"), notes->toPlainText().left(100));
        screenPicture(QStringLiteral("notes"));
        QTextCursor low(d->lastBlock()); // (the lowest paragraph that can be tapped: above the keyboard, wherever the window is)
        while (low.position() > 0 && e->viewport()->mapToGlobal(e->cursorRect(low).bottomLeft()).y() + 4 >= keyboardTop())
            low.movePosition(QTextCursor::PreviousBlock);
        note(QStringLiteral("before the tap into the text: the window is %1 pixels higher; %2").arg(windowUp()).arg(paneFacts(w)));
        fingerAt(e->viewport(), e->cursorRect(low).center());
        waitFor([&] { return e->hasFocus() && !notes->hasFocus(); }, 6000);
        settle(2000);
        screenPicture(QStringLiteral("back-in-the-text"));
        stays(QStringLiteral("in the text the window is back in its place"));
        check(mobile::keyboardTop(w) == keyboardTop(), QStringLiteral("... and the program knows where the keyboard begins"),
              QStringLiteral("%1; %2").arg(mobile::keyboardTop(w)).arg(lineFacts(e)));
        select(d->characterCount() - 1, d->characterCount() - 1);
        settle(500);
        for (int i = 0; i < 3; ++i) {
            tapKeyboard({onKeyboard(w, kEnterX, kEnterY)});
            typeOnKeyboard(w, QStringLiteral("so"));
        }
        check(e->hasFocus() && lineOf(e).bottom() < keyboardTop() && same(d->lastBlock().text(), QStringLiteral("so")), QStringLiteral("... and the line one writes in stands above it"),
              lineFacts(e) + QLatin1String(" | ") + text().right(20));
        tapKeyboard({onKeyboard(w, kEnterX, kEnterY)});
    } else {
        check(false, QStringLiteral("(the document's notes are on the screen)"));
    }
    select(d->characterCount() - 1, d->characterCount() - 1);
    settle(1500);

    // ---- a list that opens while one writes: the keyboard stays (it closed with the list), and the list stands above it
    const auto openList = [&]() -> QWidget * {
        QWidget *list = QApplication::activePopupWidget();
        return list && list->isVisible() ? list : nullptr;
    };
    const auto listFacts = [&] {
        const QWidget *list = openList();
        const QRect g = list ? list->geometry() : QRect();
        return QStringLiteral("%1 %2,%3 %4x%5; %6").arg(list ? QString::fromLatin1(list->metaObject()->className()) : QStringLiteral("no list")).arg(g.x()).arg(g.y()).arg(g.width()).arg(g.height())
                   .arg(paneFacts(w));
    };
    step(QStringLiteral("a script: the list of a scene heading's beginnings"));
    w->project()->setScriptMode(item, true);
    e->setScriptElement(QStringLiteral("Scene Heading"));
    settle(300);
    typeOnKeyboard(w, QStringLiteral("in"));
    settle(1200);
    screenPicture(QStringLiteral("script"));
    check(openList() && QGuiApplication::inputMethod()->isVisible() && same(d->lastBlock().text(), QStringLiteral("in")), QStringLiteral("the list is open, the keyboard too"),
          listFacts() + QLatin1Char(' ') + d->lastBlock().text());
    check(!openList() || openList()->geometry().bottom() <= keyboardTop(), QStringLiteral("... and the list stands above the keyboard"), listFacts());
    typeOnKeyboard(w, QStringLiteral("t"));
    check(same(d->lastBlock().text(), QStringLiteral("int")), QStringLiteral("... a further letter comes in"), d->lastBlock().text());
    if (auto *list = qobject_cast<QAbstractItemView *>(openList())) {
        fingerAt(list->viewport(), list->visualRect(list->model()->index(0, 0)).center());
        settle(800);
    }
    check(d->lastBlock().text().startsWith(QLatin1String("INT.")) && !openList(), QStringLiteral("... and a tap takes the line of the list"), d->lastBlock().text() + QLatin1String(" | ") + listFacts());
    check(e->hasFocus() && QGuiApplication::inputMethod()->isVisible(), QStringLiteral("... and one writes on"), listFacts());
    // (Enter: this keyboard corrects a word before it, "int" to "into", as in every other app; what a list then does is written down only)
    tapKeyboard({onKeyboard(w, kEnterX, kEnterY)});
    e->setScriptElement(QStringLiteral("Scene Heading"));
    settle(300);
    typeOnKeyboard(w, QStringLiteral("int"));
    settle(1200);
    tapKeyboard({onKeyboard(w, kEnterX, kEnterY)});
    fact(QStringLiteral("script: \"int\" and the keyboard's Enter gave"), text().mid(end).right(60).replace(QLatin1Char('\n'), QLatin1Char('/')));

    step(QStringLiteral("the quick search"));
    BinderItem *other = textItems(w->project()).value(1);
    QLineEdit *quick = w->findChild<QLineEdit *>(QStringLiteral("quickSearch"));
    if (other && quick && quick->isVisible()) {
        QTextCursor(w->project()->docs()->text(other->id)).insertText(QStringLiteral("The lighthouse keeper sleeps. "));
        fingerAt(quick, QPoint(60, quick->height() / 2));
        waitFor([&] { return quick->hasFocus() && QGuiApplication::inputMethod()->isVisible(); }, 6000);
        settle(1500);
        typeOnKeyboard(w, QStringLiteral("lig"));
        settle(1200);
        screenPicture(QStringLiteral("quick-search"));
        check(same(quick->text(), QStringLiteral("lig")) && openList() && QGuiApplication::inputMethod()->isVisible(), QStringLiteral("the findings show while one writes, the keyboard stays open"),
              quick->text() + QLatin1String(" | ") + listFacts());
        check(!openList() || openList()->geometry().bottom() <= keyboardTop(), QStringLiteral("... and they stand above the keyboard"), listFacts());
        typeOnKeyboard(w, QStringLiteral("hthouse"));
        settle(1200);
        check(same(quick->text(), QStringLiteral("lighthouse")) && openList(), QStringLiteral("... each further letter comes in"), quick->text() + QLatin1String(" | ") + listFacts());
        if (auto *list = qobject_cast<QAbstractItemView *>(openList())) {
            // (the first line is a heading; the project has the word in other documents, too)
            const QModelIndex line = list->model()->index(1, 0);
            const QString id = line.data(Qt::UserRole + 1).toString();
            fingerAt(list->viewport(), list->visualRect(line).center());
            const bool there = waitFor([&] { return TextEditor::shown(w->project(), id); }, 5000);
            settle(800);
            screenPicture(QStringLiteral("found"));
            check(!id.isEmpty() && there && !openList(), QStringLiteral("... and a tap on a finding opens it"), id + QLatin1String(" | ") + listFacts());
            check(same(quick->text(), QStringLiteral("lighthouse")), QStringLiteral("... and the field keeps the search"), quick->text());

            step(QStringLiteral("a tap into a line in the lower half of a long text: the keyboard comes up under it"));
            TextEditor *found = w->formatTarget();
            QScrollArea *column = nullptr;
            for (QWidget *x = found ? found->parentWidget() : nullptr; x && !column; x = x->parentWidget())
                column = qobject_cast<QScrollArea *>(x);
            if (column && !QGuiApplication::inputMethod()->isVisible()) {
                const int whole = column->viewport()->height();
                const QPoint low = column->viewport()->mapToGlobal(QPoint(column->viewport()->width() / 2, whole * 4 / 5));
                fingerAt(found->viewport(), found->viewport()->mapFromGlobal(low));
                const bool open = waitFor([] { return QGuiApplication::inputMethod()->isVisible() && QGuiApplication::inputMethod()->keyboardRectangle().height() > 100; }, 8000);
                settle(2000);
                screenPicture(QStringLiteral("low"));
                check(open && low.y() > keyboardTop() && lineOf(found).bottom() < keyboardTop(), QStringLiteral("the line that was tapped stands above the keyboard"),
                      QStringLiteral("tapped at %1; ").arg(low.y()) + lineFacts(found));
                tapKeyboard({enter, enter, enter});
                typeOnKeyboard(w, QStringLiteral("so"));
                check(lineOf(found).bottom() < keyboardTop(), QStringLiteral("... and so does the one that is written"), lineFacts(found));
                backClosesKeyboard();
                closedKeyboard(w, "Back");
                check(column->viewport()->height() == whole, QStringLiteral("... and the text has its whole view again when the keyboard is closed"),
                      QStringLiteral("%1, %2").arg(whole).arg(column->viewport()->height()));
            } else {
                check(false, QStringLiteral("(the found text is open, the keyboard closed)"), listFacts());
            }
        }
    } else {
        check(false, QStringLiteral("(the quick search is on the screen)"));
    }

    backClosesKeyboard();
    closedKeyboard(w, "Back");

    // ---- the window is up for the notes, and a finger comes down in the binder: the keyboard closes and the window goes back while the finger is on
    // the glass. What was under it is chosen (the tap was taken for a swipe)
    step(QStringLiteral("the window is up for the notes, and a finger taps in the binder"));
    BinderPanel *binder = binderOf(w);
    if (insp)
        insp->showTab(Inspector::Notes);
    settle(500);
    if (TextEditor *of = binder && insp ? notesOf(insp->item()) : nullptr) {
        intoNotes(of);
        const int up = windowUp();
        QModelIndex row;
        for (QModelIndex i = binder->tree()->indexAt(QPoint(4, 4)); i.isValid(); i = binder->tree()->indexBelow(i)) {
            const QRect r = binder->tree()->visualRect(i);
            const QPoint there = binder->tree()->viewport()->mapToGlobal(r.center());
            if (there.y() + r.height() < keyboardTop() && plat::droid::onScreen(w, there).y() > 80 && i != binder->tree()->currentIndex())
                row = i;
        }
        note(QStringLiteral("the window is %1 pixels higher; the row \"%2\"").arg(up).arg(row.data().toString()));
        if (row.isValid())
            fingerAt(binder->tree()->viewport(), binder->tree()->visualRect(row).center());
        settle(1500);
        check(up > 0 && row.isValid() && binder->tree()->currentIndex() == row, QStringLiteral("the row that was under the finger is chosen"),
              QStringLiteral("%1 instead of %2").arg(binder->tree()->currentIndex().data().toString(), row.data().toString()));
        check(windowUp() == 0, QStringLiteral("... and the window is back in its place"), QStringLiteral("%1 pixels higher").arg(windowUp()));
        screenPicture(QStringLiteral("binder"));
    } else {
        check(false, QStringLiteral("(the notes and the binder are on the screen)"));
    }
    backClosesKeyboard();
    note(QStringLiteral("what came from the keyboard: %1").arg(watch.came.join(QLatin1String(", ")).left(1500)));
    outsideSteps({QStringLiteral("ime off")}, 60000);
    noKeyboardAttached(false);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-W03 menus three levels deep, with a finger
// (Android 0.109.2) reported on 2026-12-22 from a tablet: View > Toolbars > Toolbar Size opened no further menu, a color chosen for
// the paper (press long in the text > Appearance > Paper) changed nothing and "Other..." opened no window. The cases before chose
// commands by triggering them (QAction) or with the emulator's mouse; here a finger taps every row, through Android's own input,
// on tablets with the numbers of real ones (2 and 2.125 pixels a unit), with the standard profile and with Shelin's.
namespace {
// the open menus, the first one first: "title x,y wxh"
// (as they stand on the screen, from the first one on; Qt's own front menu may be another one than the one that opened last, which
// was the fault of 2026-12-22)
QList<QMenu *> openMenus()
{
    QList<QMenu *> shown, l;
    for (QWidget *w : QApplication::topLevelWidgets())
        if (auto *m = qobject_cast<QMenu *>(w); m && m->isVisible())
            shown << m;
    for (QMenu *m : std::as_const(shown)) { // the one that no other open menu opened
        bool first = true;
        for (QMenu *o : std::as_const(shown))
            first = first && !o->actions().contains(m->menuAction());
        if (first && l.isEmpty())
            l << m;
    }
    for (bool more = !l.isEmpty(); more;) {
        more = false;
        for (QMenu *m : std::as_const(shown))
            if (!l.contains(m) && l.last()->actions().contains(m->menuAction())) {
                l << m;
                more = true;
                break;
            }
    }
    return l;
}

QString menusSeen()
{
    QStringList l;
    for (QMenu *m : openMenus()) {
        const QMargins safe = m->windowHandle() ? m->windowHandle()->safeAreaMargins() : QMargins();
        l << QStringLiteral("%1 (%2,%3 %4x%5%6)").arg(m->title().remove(QLatin1Char('&')).isEmpty() ? QStringLiteral("menu") : m->title().remove(QLatin1Char('&')))
                 .arg(m->x()).arg(m->y()).arg(m->width()).arg(m->height())
                 .arg(safe.isNull() ? QString() : QStringLiteral(", margins %1 %2 %3 %4").arg(safe.left()).arg(safe.top()).arg(safe.right()).arg(safe.bottom()));
    }
    return l.isEmpty() ? QStringLiteral("no menu is open") : l.join(QLatin1String(" > "));
}

// a finger's tap at a point of a widget, or a finger that rests there (ms)
void fingerAt(QWidget *w, const QPoint &local, int restMs)
{
    // (90 ms: a hand's tap; Android's own "input tap" goes down and up at once)
    const QPoint p = plat::droid::onScreen(w, w->mapToGlobal(local));
    outsideSteps({QStringLiteral("input touchscreen swipe %1 %2 %1 %2 %3").arg(p.x()).arg(p.y()).arg(restMs)}, 30000);
    settle(900);
}

// a tap on a row of the menu in front (its text begins with `text`, or its command name is `name`)
bool tapRow(const QString &text)
{
    const QList<QMenu *> menus = openMenus();
    QMenu *m = menus.isEmpty() ? nullptr : menus.last();
    for (QAction *a : m ? m->actions() : QList<QAction *>()) {
        if (!a->isVisible() || a->isSeparator() || !a->text().remove(QLatin1Char('&')).startsWith(text))
            continue;
        const QRect r = m->actionGeometry(a);
        const bool shown = m->rect().contains(r.center());
        note(QStringLiteral("tap on %1 (row %2,%3 %4x%5%6)").arg(text).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())
                 .arg(shown ? QString() : QStringLiteral(", out of sight")));
        fingerAt(m, r.center());
        note(QStringLiteral("then: %1").arg(menusSeen()));
        return shown;
    }
    note(QStringLiteral("no row %1: %2").arg(text, menusSeen()));
    return false;
}

void closeMenus()
{
    for (int i = 0; i < 6 && QApplication::activePopupWidget(); ++i)
        QApplication::activePopupWidget()->close();
    settle(300);
}

void menusByFinger(MainWindow *w, const QString &tag)
{
    TextEditor *e = showDoc(w, textItems(w->project()).value(0));
    settle(500);
    step(QStringLiteral("%1: View > Toolbars > Toolbar Size, tapped").arg(tag));
    AppSettings &s = AppSettings::instance();
    const int before = s.toolbarIconSize;
    QMenuBar *mb = w->menuBar();
    const auto openSize = [&] {
        for (QAction *a : mb->actions())
            if (a->text().remove(QLatin1Char('&')) == QLatin1String("View"))
                fingerAt(mb, mb->actionGeometry(a).center());
        note(QStringLiteral("View tapped: %1").arg(menusSeen()));
        return tapRow(QStringLiteral("Toolbars")) && tapRow(QStringLiteral("Toolbar Size"));
    };
    const bool rows = openSize();
    auto *size = w->findChild<QMenu *>(QStringLiteral("toolbarSizeMenu"));
    check(rows && size && size->isVisible(), QStringLiteral("%1: Toolbar Size opens its menu").arg(tag), menusSeen());
    outsideSteps({QStringLiteral("screen size-%1").arg(tag)}, 30000);
    const QString other = before == 32 ? QStringLiteral("Small") : QStringLiteral("Large");
    if (size && size->isVisible())
        tapRow(other);
    check(s.toolbarIconSize != before, QStringLiteral("%1: %2 changes the toolbars' size").arg(tag, other), QString::number(s.toolbarIconSize));
    closeMenus();
    if (QAction *back = action(w, before == 16 ? QStringLiteral("toolbarSizeSmall") : before == 32 ? QStringLiteral("toolbarSizeLarge") : QStringLiteral("toolbarSizeNormal")))
        back->trigger();
    settle(500);

    if (!e)
        return;
    for (const bool otherColor : {false, true}) {
        step(QStringLiteral("%1: Appearance > Paper > %2, tapped").arg(tag, otherColor ? QStringLiteral("Other...") : QStringLiteral("Green")));
        const QColor was = theme::color(theme::Role::EditorPaper);
        fingerAt(e->viewport(), QPoint(e->viewport()->width() / 2, qMin(60, e->viewport()->height() / 2)), 1300);
        note(QStringLiteral("a finger rested in the text: %1").arg(menusSeen()));
        bool on = tapRow(QStringLiteral("Appearance")) && tapRow(QStringLiteral("Paper"));
        const QList<QMenu *> menus = openMenus();
        on = on && !menus.isEmpty() && menus.last()->objectName() == QLatin1String("lookColor_editorPaper");
        check(on, QStringLiteral("%1: the colors for the paper are listed").arg(tag), menusSeen());
        outsideSteps({QStringLiteral("screen paper-%1-%2").arg(tag).arg(otherColor ? 2 : 1)}, 30000);
        if (!otherColor) {
            if (on)
                tapRow(QStringLiteral("Green"));
            settle(500);
            const QColor now = theme::color(theme::Role::EditorPaper);
            const QColor seen = e->viewport()->grab().toImage().pixelColor(4, 4);
            check(now != was && e->palette().color(QPalette::Base) == now, QStringLiteral("%1: the paper has the color chosen").arg(tag),
                  QStringLiteral("%1 -> %2, the page shows %3").arg(was.name(), now.name(), seen.name()));
        } else {
            // (the color window holds the case until it is closed: looked at and closed from a timer)
            bool came = false, front = false;
            QRect at;
            QTimer look;
            QObject::connect(&look, &QTimer::timeout, w, [&] {
                auto *d = qobject_cast<QColorDialog *>(QApplication::activeModalWidget());
                if (!d || came)
                    return;
                came = true;
                at = d->frameGeometry();
                front = d->isVisible() && QGuiApplication::focusWindow() == d->windowHandle();
                outsideSteps({QStringLiteral("screen color-%1").arg(tag)}, 30000);
                d->reject();
            });
            look.start(1500);
            if (on)
                tapRow(QStringLiteral("Other"));
            waitFor([&] { return came; }, 6000);
            settle(500);
            check(came, QStringLiteral("%1: Other... opens the color window").arg(tag), menusSeen());
            check(!came || (front && w->screen()->availableGeometry().contains(at)), QStringLiteral("%1: ... in front, inside the screen").arg(tag),
                  QStringLiteral("%1,%2 %3x%4").arg(at.x()).arg(at.y()).arg(at.width()).arg(at.height()));
        }
        closeMenus();
    }
}
} // namespace

void caseAW03()
{
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project())
        return;
    if (QAction *full = action(w, QStringLiteral("smallChoiceFull")))
        full->trigger();
    waitFor([w] { return w->devicePixelRatioF() > 1.9 && w->width() > w->height(); }, 15000);
    settle(1500);
    menusByFinger(w, QStringLiteral("default"));
    w->switchProfile(profiles::builtInName());
    settle(1500);
    menusByFinger(w, QStringLiteral("shelins"));
    answerBoxLater(300, QMessageBox::Yes); // (Default keeps fewer backups than Shelin's: the program asks first)
    w->switchProfile(profiles::defaultName());
    settle(800);
    outsideSteps({QStringLiteral("ime off")}, 60000);
    settle(1500);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-W04 the tablet turned: the menu bar and the toolbars
// (Android 0.109.2) reported on 2026-12-22: after the profile Shelin's was chosen and the tablet turned, the toolbars were partly
// hidden when it was held wide (right when held upright), and the menu bar and the toolbars were gone until the next start.
namespace {
// what is wrong with the window's upper part (nothing: ""): the window's place, the menu bar, the rows of toolbars
// lowerCovered: the lowest rows are not looked at (the keyboard lies over them, or the window's parts ask for more than there is)
QStringList upperPart(MainWindow *w, bool keyboardOpen, bool lowerCovered)
{
    QStringList bad;
    const WinFacts f = windowFacts();
    const qreal dpr = w->devicePixelRatioF();
    const QRect safe = f.decor.marginsRemoved(f.shown);
    if (!f.ok)
        return {QStringLiteral("Android named no numbers: %1").arg(f.raw)};
    if (f.qt.top() < f.decor.top() - 1 || f.qt.left() < f.decor.left() - 1)
        bad << QStringLiteral("the program stands at %1,%2").arg(f.qt.x()).arg(f.qt.y());
    if (f.qt.width() > f.decor.width() + 2 || f.qt.height() > f.decor.height() + 2)
        bad << QStringLiteral("the program is larger than the screen: %1x%2 of %3x%4").arg(f.qt.width()).arg(f.qt.height()).arg(f.decor.width()).arg(f.decor.height());
    if (!keyboardOpen && (qAbs(w->width() * dpr - f.qt.width()) > 3 || qAbs(w->height() * dpr - f.qt.height()) > 3))
        bad << QStringLiteral("the window counts on %1x%2, its place is %3x%4").arg(qRound(w->width() * dpr)).arg(qRound(w->height() * dpr)).arg(f.qt.width()).arg(f.qt.height());
    if (!w->menuBar()->isVisible())
        bad << QStringLiteral("the menu bar is hidden");
    const QStringList out = outsideOf(w, f.qt, safe);
    for (const QString &o : out)
        if (!lowerCovered || o.contains(QLatin1String("Bar")) || o.contains(QLatin1String("Toolbar")))
            bad << QStringLiteral("outside: %1").arg(o);
    QList<QToolBar *> bars;
    for (QToolBar *t : w->findChildren<QToolBar *>())
        if (t->window() == w && t->isVisible())
            bars << t;
    if (bars.size() < 3)
        bad << QStringLiteral("only %1 toolbars are shown").arg(bars.size());
    for (int i = 0; i < bars.size(); ++i) {
        QToolBar *t = bars[i];
        const QRect r(t->mapTo(w, QPoint(0, 0)), t->size());
        // (Qt's "more" button alone says nothing: it stays on for a while when the bar has got all the room it needs)
        QStringList away;
        for (QAction *a : t->actions())
            if (QWidget *b = t->widgetForAction(a); b && a->isVisible() && !b->isVisible())
                away << (a->text().isEmpty() ? b->objectName() : a->text());
        if (!away.isEmpty())
            bad << QStringLiteral("%1 has no room for all its buttons (%2 of %3): %4").arg(t->objectName()).arg(t->width()).arg(t->sizeHint().width()).arg(away.join(QLatin1String(", ")));
        for (QWidget *b : t->findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
            if (b->isVisible() && !t->rect().adjusted(-1, -1, 1, 1).contains(b->geometry()))
                bad << QStringLiteral("%1 cuts %2").arg(t->objectName(), b->objectName().isEmpty() ? QString::fromLatin1(b->metaObject()->className()) : b->objectName());
        for (int j = i + 1; j < bars.size(); ++j)
            if (r.intersects(QRect(bars[j]->mapTo(w, QPoint(0, 0)), bars[j]->size())))
                bad << QStringLiteral("%1 lies over %2").arg(t->objectName(), bars[j]->objectName());
    }
    return bad;
}

// The menu bar and the first toolbar as the screen shows them (Android's own picture of the screen; the program's own numbers are
// right also when the screen shows something else: a window larger than the screen lost its top, the report of 2026-12-22)
QStringList notOnScreen(MainWindow *w, const QImage &screen)
{
    QStringList bad;
    if (screen.isNull())
        return {QStringLiteral("no picture of the screen")};
    for (QWidget *part : {static_cast<QWidget *>(w->menuBar()), w->findChild<QWidget *>(QStringLiteral("mainToolbar"))}) {
        if (!part || !part->isVisible())
            continue;
        const int percent = shownAsDrawn(part, screen);
        note(QStringLiteral("%1 on the screen: %2 percent as drawn").arg(part->objectName().isEmpty() ? QStringLiteral("menu bar") : part->objectName()).arg(percent));
        if (percent < 75)
            bad << QStringLiteral("%1 is not on the screen where it belongs (%2 percent)").arg(part->objectName().isEmpty() ? QStringLiteral("menu bar") : part->objectName()).arg(percent);
    }
    return bad;
}

void turned(MainWindow *w, const QString &tag, int way, bool keyboardOpen = false, bool moreThanThereIs = false)
{
    static int n = 0;
    ++n;
    outsideSteps({QStringLiteral("rotate %1").arg(way)}, 30000);
    waitFor([w, way] { const QSize s = w->screen()->size(); return way ? s.height() > s.width() : s.width() > s.height(); }, 10000);
    settle(2000);
    const WinFacts f = windowFacts();
    note(QStringLiteral("%1, %2: %3; Android: %4; least size %5x%6; state %7").arg(tag, way ? QStringLiteral("upright") : QStringLiteral("wide"), paneFacts(w), f.raw)
             .arg(w->minimumSizeHint().width()).arg(w->minimumSizeHint().height()).arg(int(w->windowState())));
    const QString picture = QStringLiteral("%1-%2-%3").arg(n, 2, 10, QLatin1Char('0')).arg(tag, way ? QStringLiteral("upright") : QStringLiteral("wide"));
    const QStringList bad = upperPart(w, keyboardOpen, keyboardOpen || moreThanThereIs) + notOnScreen(w, screenPicture(picture));
    check(bad.isEmpty(), QStringLiteral("%1, turned %2: the menu bar and every toolbar in full").arg(tag, way ? QStringLiteral("upright") : QStringLiteral("wide")),
          bad.mid(0, 8).join(QLatin1String("; ")));
    if (!keyboardOpen)
        check(w->isUpright() == (way == 1), QStringLiteral("... and the panes follow"), paneFacts(w));
}
} // namespace

void caseAW04()
{
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    noKeyboardAttached(true);
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project()) {
        noKeyboardAttached(false);
        return;
    }
    if (QAction *full = action(w, QStringLiteral("smallChoiceFull")))
        full->trigger();
    waitFor([w] { return w->devicePixelRatioF() > 1.9 && w->width() > w->height(); }, 15000);
    settle(1500);
    TextEditor *e = showDoc(w, textItems(w->project()).value(0));
    step(QStringLiteral("the standard toolbars, turned to and fro"));
    for (int way : {0, 1, 0, 1, 0})
        turned(w, QStringLiteral("default"), way);
    step(QStringLiteral("the profile Shelin's chosen with the on-screen keyboard open, then turned"));
    if (e) {
        fingerAt(e->viewport(), QPoint(e->viewport()->width() / 2, e->viewport()->height() / 3));
        check(openKeyboard(w, e), QStringLiteral("Android's on-screen keyboard is open"), paneFacts(w));
    }
    w->switchProfile(profiles::builtInName());
    settle(1500);
    turned(w, QStringLiteral("keyboard"), 0, true);
    turned(w, QStringLiteral("keyboard"), 1, true);
    turned(w, QStringLiteral("keyboard"), 0, true);
    backClosesKeyboard();
    QGuiApplication::inputMethod()->hide();
    closedKeyboard(w, "Back");
    step(QStringLiteral("Shelin's without the keyboard, turned to and fro"));
    for (int way : {0, 1, 0, 1, 0})
        turned(w, QStringLiteral("shelins"), way);
    step(QStringLiteral("the profile chosen while the tablet is held upright, then turned"));
    answerBoxLater(300, QMessageBox::Yes); // (Default keeps fewer backups than Shelin's: the program asks first)
    w->switchProfile(profiles::defaultName());
    settle(800);
    turned(w, QStringLiteral("back"), 1);
    w->switchProfile(profiles::builtInName());
    settle(1500);
    turned(w, QStringLiteral("chosen-upright"), 1);
    turned(w, QStringLiteral("chosen-upright"), 0);
    // what the tablet of the report did in the end: the window's parts ask for more room than the screen has, for a moment or for
    // longer (the panes of an upright window in a wide one); the window grew and stayed as large, and its top was not shown
    step(QStringLiteral("the window's parts ask for more room than the screen has"));
    if (QWidget *parts = w->findChild<QWidget *>(QStringLiteral("editorArea"))) {
        const int least = parts->minimumHeight();
        parts->setMinimumHeight(w->height() + 200);
        settle(800);
        turned(w, QStringLiteral("more-room"), 0, false, true);
        parts->setMinimumHeight(least);
        settle(800);
        turned(w, QStringLiteral("less-again"), 0);
    }
    step(QStringLiteral("a window with a size of its own (a saved layout with the window's size), then turned"));
    w->showNormal();
    w->resize(700, 500);
    settle(1200);
    turned(w, QStringLiteral("own-size"), 1);
    turned(w, QStringLiteral("own-size"), 0);
    answerBoxLater(300, QMessageBox::Yes);
    w->switchProfile(profiles::defaultName());
    settle(800);
    outsideSteps({QStringLiteral("ime off")}, 60000);
    noKeyboardAttached(false);
    settle(1500);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-W05 every entry of the View menu, with a finger
// (Android 0.109.2) reported on 2026-12-22 from a 12-inch tablet (2,944 x 1,840 pixels, Android 16; no keyboard
// attached, the on-screen keyboard closed): most entries of the View menu did nothing, no other layout, no other color, and the
// colors of the project were not shown. The other cases chose the commands by triggering them and read the settings. Here every
// entry is tapped as a hand taps (90 ms, trembling; TestInput.java "tap"), on a screen of that tablet's size, and what the whole
// screen shows before and after is compared picture by picture (Android's own screencap, not the window's own drawing).
namespace {
constexpr int kTapMs = 90;

// (how long the finger really stayed down comes back: a slow emulator can make it several times as long)
qint64 handTap(QWidget *w, const QPoint &local, int ms = kTapMs)
{
    const QPoint p = plat::droid::onScreen(w, w->mapToGlobal(local));
    QElapsedTimer took;
    took.start();
    plat::droid::mouse({QStringLiteral("tap %1 %2 %3").arg(p.x()).arg(p.y()).arg(ms)});
    const qint64 down = took.elapsed() - 250;   // (what plat::droid::mouse() waits after the last step)
    settle(ms > 400 ? 700 : 350);
    return down;
}

// how many pixels of the program's part of the screen differ (a blinking cursor is a few dozen)
int changedPixels(const QImage &a, const QImage &b, const QRect &part)
{
    if (a.isNull() || b.isNull())
        return -1;
    if (a.size() != b.size())
        return a.width() * a.height();
    const QRect r = part.intersected(a.rect());
    int n = 0;
    for (int y = r.top(); y <= r.bottom(); ++y) {
        const QRgb *pa = reinterpret_cast<const QRgb *>(a.constScanLine(y)), *pb = reinterpret_cast<const QRgb *>(b.constScanLine(y));
        for (int x = r.left(); x <= r.right(); ++x)
            n += pa[x] != pb[x];
    }
    return n;
}

QRect programPart()
{
    const WinFacts f = windowFacts();
    return f.qt.intersected(f.decor.marginsRemoved(f.shown));
}

QAction *rowOf(QMenu *m, const QString &text)
{
    for (QAction *a : m ? m->actions() : QList<QAction *>())
        if (a->isVisible() && !a->isSeparator() && a->text().remove(QLatin1Char('&')) == text)
            return a;
    return nullptr;
}

struct Tapped {
    bool found = false;     // the row is in the open menu and in sight
    bool acted = false;     // its command ran
    bool opened = false;    // its menu opened
    QString window;         // a window it opened (closed again)
};

// a tap on a row of the menu in front. A row out of sight is brought in with the menu's own arrow, as a finger does
Tapped handTapRow(MainWindow *w, const QString &text, const QString &pictureOfWindow = QString())
{
    Tapped t;
    QPointer<QMenu> m = openMenus().isEmpty() ? nullptr : openMenus().last();
    QPointer<QAction> a = rowOf(m, text);
    if (!a)
        return t;
    for (int i = 0; m && a && i < 8 && !m->rect().adjusted(0, 8, 0, -8).contains(m->actionGeometry(a).center()); ++i) {
        const bool below = m->actionGeometry(a).center().y() > m->height() / 2;
        handTap(m, QPoint(m->width() / 2, below ? m->height() - 6 : 6), 700);
    }
    if (!m || !a || !m->rect().contains(m->actionGeometry(a).center())) {
        note(QStringLiteral("%1 stays out of sight: %2").arg(text, menusSeen()));
        return t;
    }
    t.found = true;
    const QObject guard;
    QObject::connect(a, &QAction::triggered, &guard, [&t] { t.acted = true; });
    // a window that opens holds the case: looked at and closed from a timer
    QTimer look;
    int rounds = 0;
    QObject::connect(&look, &QTimer::timeout, w, [&] {
        QWidget *d = QApplication::activeModalWidget();
        if (!d || !d->isVisible() || ++rounds < 3)
            return;
        look.stop();
        const QRect at = d->frameGeometry();
        t.window = QStringLiteral("%1 \"%2\" %3,%4 %5x%6").arg(QString::fromLatin1(d->metaObject()->className()), d->windowTitle())
                       .arg(at.x()).arg(at.y()).arg(at.width()).arg(at.height());
        if (!pictureOfWindow.isEmpty())
            screenPicture(pictureOfWindow);
        if (auto *dlg = qobject_cast<QDialog *>(d))
            dlg->reject();
        else
            d->close();
    });
    look.start(400);
    QPointer<QMenu> sub = a->menu();
    handTap(m, m->actionGeometry(a).center());
    if (sub)
        waitFor([&] { return !sub || sub->isVisible(); }, 1500);
    else
        waitFor([&] { return t.acted; }, 1500);
    settle(500);
    t.opened = sub && sub->isVisible();
    return t;
}

// the menu bar's View menu and the rows on the way to an entry, tapped; the last menu is open then
bool wayTo(MainWindow *w, const QStringList &path, QString *stuck)
{
    closeMenus();
    QMenuBar *mb = w->menuBar();
    // (the small interface has no menu bar: its first round button opens a menu with all of them)
    if (QWidget *round = mb->isVisible() ? nullptr : w->smallButton(QStringLiteral("menu"))) {
        handTap(round, round->rect().center());
        if (!waitFor([] { return qobject_cast<QMenu *>(QApplication::activePopupWidget()) != nullptr; }, 1500) || !handTapRow(w, path.first()).opened) {
            *stuck = QStringLiteral("the small interface's menu, ") + path.first();
            return false;
        }
    }
    for (QAction *a : mb->isVisible() ? mb->actions() : QList<QAction *>())
        if (a->text().remove(QLatin1Char('&')) == path.first())
            handTap(mb, mb->actionGeometry(a).center());
    if (!waitFor([] { return qobject_cast<QMenu *>(QApplication::activePopupWidget()) != nullptr; }, 1500)) {
        *stuck = path.first();
        return false;
    }
    for (int i = 1; i < path.size() - 1; ++i)
        if (!handTapRow(w, path.at(i)).opened) {
            *stuck = path.mid(0, i + 1).join(QLatin1String(" > "));
            return false;
        }
    return true;
}

void entriesOf(QMenu *m, const QStringList &path, QList<QStringList> *out)
{
    for (QAction *a : m->actions()) {
        if (a->isSeparator() || !a->isVisible())
            continue;
        const QStringList p = path + QStringList(a->text().remove(QLatin1Char('&')));
        if (a->menu())
            entriesOf(a->menu(), p, out);
        else
            *out << p;
    }
}

// the paper as the screen shows it: the color that most of the text's part of the screen has
QColor paperOnScreen(TextEditor *e, const QImage &screen)
{
    QWidget *vp = e->viewport();
    const QRect part = vp->visibleRegion().boundingRect().adjusted(4, 4, -4, -4);
    QHash<QRgb, int> seen;
    QRgb most = 0;
    for (int i = 0; i < 40; ++i)
        for (int k = 0; k < 40; ++k) {
            const QPoint p = plat::droid::onScreen(vp, vp->mapToGlobal(part.topLeft() + QPoint(part.width() * i / 40, part.height() * k / 40)));
            if (!screen.rect().contains(p))
                continue;
            const QRgb c = screen.pixel(p);
            if (++seen[c] > seen.value(most))
                most = c;
        }
    return seen.isEmpty() ? QColor() : QColor(most);
}

bool alike(const QColor &a, const QColor &b)
{
    return a.isValid() && b.isValid() && qAbs(a.red() - b.red()) < 6 && qAbs(a.green() - b.green()) < 6 && qAbs(a.blue() - b.blue()) < 6;
}

// the text's menu, as a finger opens it: a word selected, and a tap on it; on an empty page the finger rests
void textMenu(TextEditor *e)
{
    closeMenus();
    if (e->document()->isEmpty()) {
        fingerAt(e->viewport(), QPoint(e->viewport()->width() / 2, qMin(80, e->viewport()->height() / 2)), 700);
        waitFor([] { return !openMenus().isEmpty(); }, 2000);
        note(QStringLiteral("a finger rested on the empty page: %1").arg(menusSeen()));
        return;
    }
    QTextCursor c = e->textCursor();
    c.setPosition(0);
    c.movePosition(QTextCursor::NextWord, QTextCursor::KeepAnchor);
    e->setTextCursor(c);
    settle(300);
    const QTextCursor word = c;
    const int end = c.selectionEnd();
    c.setPosition(c.selectionStart());
    const QRect from = e->cursorRect(c);
    c.setPosition(qMax(1, end - 1));
    const QRect to = e->cursorRect(c);
    // (a tap that a slow emulator makes last 0.4 s and more is Android's own long press, which opens no menu: tapped again, as in
    // cs_hands.cpp; a short tap without a menu is not repeated)
    for (int i = 0; i < 4; ++i) {
        const qint64 ms = handTap(e->viewport(), QPoint((from.left() + to.left()) / 2, from.center().y()));
        waitFor([] { return !openMenus().isEmpty(); }, 2000);
        note(QStringLiteral("a tap on the selected word, %1 ms: %2").arg(ms).arg(menusSeen()));
        if (!openMenus().isEmpty() || ms < 400)
            break;
        settle(1500);
        e->setTextCursor(word);
        settle(300);
    }
}

// the paper's color from the text's menu; what the screen shows then
void paperByHand(MainWindow *w, const QString &tag)
{
    TextEditor *e = showDoc(w, textItems(w->project()).value(0));
    if (!e)
        return;
    settle(800);
    QImage was = screenPicture(QStringLiteral("paper-%1-0").arg(tag));
    const QColor before = theme::color(theme::Role::EditorPaper);
    check(alike(paperOnScreen(e, was), before), QStringLiteral("%1: the screen shows the project's paper").arg(tag),
          QStringLiteral("the project's %1, the screen's %2").arg(before.name(), paperOnScreen(e, was).name()));
    int n = 0;
    for (const QString &name : {QStringLiteral("Green"), QStringLiteral("Yellow")}) {
        // (first on the page as it is, an empty one in this project; then with a text)
        if (n > 0 && e->document()->isEmpty())
            e->setPlainText(QStringLiteral("Harbor bells rang in the fog."));
        step(QStringLiteral("%1: %2 > Appearance > Paper > %3").arg(tag, e->document()->isEmpty() ? QStringLiteral("a finger rests on the empty page")
                                                                                                  : QStringLiteral("a tap on selected text"), name));
        const QColor had = theme::color(theme::Role::EditorPaper); // (the round before this one ended with Yellow)
        textMenu(e);
        const bool a1 = handTapRow(w, QStringLiteral("Appearance")).opened;
        QMenu *front = openMenus().isEmpty() ? nullptr : openMenus().last();
        QString paper;
        for (QAction *a : front ? front->actions() : QList<QAction *>())
            if (a->menu() && a->menu()->objectName() == QLatin1String("lookColor_editorPaper"))
                paper = a->text().remove(QLatin1Char('&'));
        const bool a2 = a1 && handTapRow(w, paper).opened;
        const Tapped t = a2 ? handTapRow(w, name) : Tapped();
        settle(700);
        const QColor now = theme::color(theme::Role::EditorPaper);
        const QImage is = screenPicture(QStringLiteral("paper-%1-%2").arg(tag).arg(++n));
        check(t.acted && now != had && alike(paperOnScreen(e, is), now), QStringLiteral("%1: the screen shows the paper in %2").arg(tag, name),
              QStringLiteral("Appearance %1, Paper %2, %3 ran %4; the project's %5, the screen's %6").arg(a1).arg(a2).arg(name).arg(t.acted)
                  .arg(now.name(), paperOnScreen(e, is).name()));
    }
    step(QStringLiteral("%1: ... > Other...").arg(tag));
    textMenu(e);
    handTapRow(w, QStringLiteral("Appearance"));
    QMenu *front = openMenus().isEmpty() ? nullptr : openMenus().last();
    QString paper;
    for (QAction *a : front ? front->actions() : QList<QAction *>())
        if (a->menu() && a->menu()->objectName() == QLatin1String("lookColor_editorPaper"))
            paper = a->text().remove(QLatin1Char('&'));
    handTapRow(w, paper);
    const Tapped other = handTapRow(w, QStringLiteral("Other..."), QStringLiteral("other-%1").arg(tag));
    check(other.window.contains(QLatin1String("Color")), QStringLiteral("%1: Other... opens the color window").arg(tag),
          other.window.isEmpty() ? menusSeen() : other.window);
    closeMenus();
}
} // namespace

void caseAW05()
{
    outsideSteps({QStringLiteral("ime off"), QStringLiteral("rotate 0")}, 60000);
    // the project has a paper of its own from the start, as a project made on a computer has
    const QString project = fixtureCopy(QStringLiteral("fx1-qb"));
    const QString settings = QFileInfo(project).absolutePath() + QStringLiteral("/settings"); // (beside the project's file)
    QDir().mkpath(settings);
    writeText(settings + QStringLiteral("/look.json"),
              "{ \"version\": 1, \"theme\": \"light\", \"colors\": { \"editorPaper\": \"#c8e0f0\", \"binderBackground\": \"#f0d8c0\" } }\n");
    MainWindow *w = openWindow(project);
    if (!w || !w->project())
        return;
    if (QAction *full = action(w, QStringLiteral("smallChoiceFull")))
        full->trigger();
    waitFor([w] { return w->devicePixelRatioF() > 1.9 && w->width() > 1400; }, 15000);
    settle(1500);
    note(QStringLiteral("%1; Android: %2").arg(paneFacts(w), windowFacts().raw));
    check(theme::color(theme::Role::EditorPaper) == QColor(0xc8, 0xe0, 0xf0), QStringLiteral("the project's own paper is in use"),
          theme::color(theme::Role::EditorPaper).name());
    paperByHand(w, QStringLiteral("own"));

    step(QStringLiteral("every entry of the View menu, tapped"));
    QList<QStringList> all;
    for (QAction *a : w->menuBar()->actions())
        if (a->menu() && a->text().remove(QLatin1Char('&')) == QLatin1String("View"))
            entriesOf(a->menu(), {QStringLiteral("View")}, &all);
    // (Import Theme opens Android's own file window, another app; Full Screen and Focus Mode have cases of their own: A-W01, S-V09)
    const QStringList away = {QStringLiteral("Import Theme…"), QStringLiteral("Full Screen"), QStringLiteral("Focus Mode")};
    const QRect part = programPart();
    QImage before = screenPicture(QStringLiteral("view-000"));
    QStringList dead, still, unreached;
    int n = 0;
    for (const QStringList &path : std::as_const(all)) {
        const QString name = path.join(QLatin1String(" > "));
        if (away.contains(path.last()))
            continue;
        ++n;
        answerBoxLater(900, QMessageBox::Yes); // (a profile's question: which backups are kept)
        QString stuck;
        const bool open = wayTo(w, path, &stuck);
        QAction *row = open ? rowOf(openMenus().last(), path.last()) : nullptr;
        if (row && !row->isEnabled()) {
            note(QStringLiteral("%1: off").arg(name));
            continue;
        }
        const Tapped t = row ? handTapRow(w, path.last(), QStringLiteral("view-%1-window").arg(n, 3, 10, QLatin1Char('0'))) : Tapped();
        const bool menuLeft = QApplication::activePopupWidget() != nullptr;
        const QString left = menuLeft ? menusSeen() : QString();
        closeMenus();
        const QImage after = screenPicture(QStringLiteral("view-%1").arg(n, 3, 10, QLatin1Char('0')));
        const int px = changedPixels(before, after, part);
        before = after;
        note(QStringLiteral("%1. %2: %3, %4 pixels changed%5%6").arg(n).arg(name, !open ? QStringLiteral("not reached (stuck at %1)").arg(stuck)
                                                                                     : !t.found ? QStringLiteral("not in the open menu") : t.acted ? QStringLiteral("ran") : QStringLiteral("DID NOT RUN"))
                 .arg(px).arg(t.window.isEmpty() ? QString() : QStringLiteral(", window ") + t.window, left.isEmpty() ? QString() : QStringLiteral(", still open: ") + left));
        if (!open || !t.found)
            unreached << name;
        else if (!t.acted)
            dead << name;
        else if (px < 400 && t.window.isEmpty())
            still << name;
    }
    check(unreached.isEmpty(), QStringLiteral("every entry of the View menu can be reached with a finger"), unreached.join(QLatin1String("; ")));
    check(dead.isEmpty(), QStringLiteral("every entry tapped runs"), dead.join(QLatin1String("; ")));
    note(QStringLiteral("ran, and the screen stayed as it was: %1").arg(still.join(QLatin1String("; "))));

    step(QStringLiteral("the profile Shelin's, chosen by hand, turned to and fro, and the paper again"));
    answerBoxLater(900, QMessageBox::Yes);
    QString stuck;
    if (wayTo(w, {QStringLiteral("View"), QStringLiteral("Profiles"), profiles::builtInName()}, &stuck))
        handTapRow(w, profiles::builtInName());
    settle(2000);
    if (QAction *full = action(w, QStringLiteral("smallChoiceFull")))
        full->trigger();
    paperByHand(w, QStringLiteral("shelins"));
    turned(w, QStringLiteral("lenovo"), 1);
    turned(w, QStringLiteral("lenovo"), 0);
    paperByHand(w, QStringLiteral("turned"));
    answerBoxLater(300, QMessageBox::Yes);
    w->switchProfile(profiles::defaultName());
    settle(800);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-R02 real models on the tablet's processor
// (Android 0.106.0, item 162) the engine packages of this build put in place as the program does with the ones it carries (0.114.0), then Speech
// Transcription with Whisper Large v3 Turbo and Read Aloud with Pocket TTS's English voice on the emulated tablet's processor. The
// times are noted, not judged (an emulated processor is no tablet's); the words and the reading are checked. The script puts the
// packages into <build>/addons-dist/engines and the models into <build>/models/<id> (android-system-test.sh, fetch_models).
namespace {
// a model's files from <build>/models/<id> into the program's folder of that model, as a finished download leaves them
bool placeModel(const QString &id, QString *first)
{
    const QString from = ctx().buildDir + QStringLiteral("/models/") + id;
    const QString to = ai::modelDir(id);
    QDir().mkpath(to);
    bool any = false;
    for (const QFileInfo &fi : QDir(from).entryInfoList(QDir::Files, QDir::Name)) {
        QFile::remove(to + QLatin1Char('/') + fi.fileName());
        if (!QFile::copy(fi.absoluteFilePath(), to + QLatin1Char('/') + fi.fileName()))
            return false;
        if (first && first->isEmpty())
            *first = to + QLatin1Char('/') + fi.fileName();
        any = true;
    }
    return any && writeText(to + QStringLiteral("/.checked"), "ok");
}
} // namespace

void caseAR02()
{
    const QString engines = ctx().buildDir + QStringLiteral("/addons-dist/engines");
    const QString aiPkg = engines + QStringLiteral("/ai-engine-android-x86_64.qbpkg");
    const QString voicePkg = engines + QStringLiteral("/voice-engine-android-x86_64.qbpkg");
    step(QStringLiteral("the engines, put in place as at the first start"));
    check(QFileInfo::exists(aiPkg) && QFileInfo::exists(voicePkg), QStringLiteral("(this build's engine packages are on the tablet)"),
          QDir(engines).entryList(QDir::Files).join(QLatin1String(", ")));
    QStringList log;
    QString err;
    qputenv("QB_BUNDLED_ADDONS", engines.toUtf8()); // (in place of the folder in the APK)
    QElapsedTimer t;
    t.start();
    const bool aiOk = addons::putBundledBack({QStringLiteral("ai-engine")}, &log, &err);
    check(aiOk, QStringLiteral("the AI engine's package installs on the tablet"), err);
    const bool voiceOk = addons::putBundledBack({QStringLiteral("voice-engine")}, &log, &err);
    check(voiceOk, QStringLiteral("the voice engine's package installs on the tablet"), err);
    check(addons::isPart(QStringLiteral("ai-engine")) && addons::isIntact(QStringLiteral("ai-engine")) && addons::isIntact(QStringLiteral("voice-engine")),
          QStringLiteral("both are parts of the program with all their files"));
    fact(QStringLiteral("A-R02 install"), QStringLiteral("%1 ms").arg(t.elapsed()));
    ai::Engine::instance().packageChanged();
    QString why;
    t.restart();
    const bool loaded = ai::Engine::instance().isInstalled() && ai::Engine::instance().ensureLoaded(&why);
    check(loaded, QStringLiteral("the installed AI engine loads (whisper.cpp and qwentts.cpp for the tablet's processor)"), why);
    fact(QStringLiteral("A-R02 engine load"), QStringLiteral("%1 ms").arg(t.elapsed()));

    step(QStringLiteral("Speech Transcription: Whisper Large v3 Turbo on the processor"));
    QString whisper;
    const bool placed = placeModel(QStringLiteral("whisper-large-v3-turbo-q8"), &whisper);
    check(placed, QStringLiteral("(the Whisper model is in the program's folder)"), whisper);
    const QString wav = jfkSample();
    check(!wav.isEmpty(), QStringLiteral("(the sample recording is there)"));
    if (loaded && placed && !wav.isEmpty()) {
        t.restart();
        const ai::AsrCheckResult r = ai::checkAsrModel(whisper, wav);
        const double secs = t.elapsed() / 1000.0;
        fact(QStringLiteral("A-R02 whisper"), QStringLiteral("%1 s for %2 s of sound: %3").arg(secs, 0, 'f', 1).arg(r.audioSeconds, 0, 'f', 1)
                                                  .arg(r.ok ? r.text.left(200) : r.error.left(200)));
        check(r.ok && r.text.contains(QLatin1String("country"), Qt::CaseInsensitive),
              QStringLiteral("Whisper writes the recording's words on the tablet's processor (%1 s)").arg(secs, 0, 'f', 1),
              r.ok ? r.text.left(200) : r.error.left(200));
    }

    step(QStringLiteral("Read Aloud: Pocket TTS's English voice on the processor"));
    check(placeModel(QStringLiteral("pocket-en"), nullptr), QStringLiteral("(the Pocket TTS voice is in the program's folder)"));
    readaloud::Settings rs = readaloud::Config::instance().get();
    rs.engine = QStringLiteral("pocket");
    rs.language = QStringLiteral("en");
    rs.voice = QStringLiteral("female1");
    rs.device = QStringLiteral("cpu");
    rs.barShown = true;
    rs.settingsOpened = true;
    readaloud::Config::instance().set(rs);
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project())
        return;
    readaloud::Controller *ctl = w->readAloud();
    TextEditor *ed = showDoc(w, textItems(w->project()).value(3));
    if (ctl && ed) {
        const QString body = QStringLiteral("The tablet reads this sentence aloud. And then a second one.");
        ed->setPlainText(body);
        ed->setFocus();
        QTextCursor c = ed->textCursor();
        c.setPosition(0);
        ed->setTextCursor(c);
        settle(300);
        int sentences = 0;
        qint64 firstMs = -1;
        QString failure;
        QObject guard;   // (the connections end with this block)
        t.restart();
        QObject::connect(&ctl->session(), &readaloud::Session::sentence, &guard, [&](int, int len) {
            if (len > 0) {
                ++sentences;
                if (firstMs < 0)
                    firstMs = t.elapsed();
            }
        });
        QObject::connect(&ctl->session(), &readaloud::Session::failed, &guard, [&](const QString &m) { failure = m; });
        bool done = false, completed = false;
        QObject::connect(&ctl->session(), &readaloud::Session::finished, &guard, [&](bool all) { done = true; completed = all; });
        ctl->playAction()->trigger();
        waitFor([&] { return done || !failure.isEmpty(); }, 300000);
        fact(QStringLiteral("A-R02 pocket"), QStringLiteral("first sentence after %1 ms, the end after %2 ms, %3 sentence(s)%4")
                                                 .arg(firstMs).arg(t.elapsed()).arg(sentences)
                                                 .arg(failure.isEmpty() ? QString() : QStringLiteral(", failed: ") + failure));
        check(done && completed && sentences == 2 && failure.isEmpty(),
              QStringLiteral("Pocket TTS reads both sentences to the end (the first after %1 s)").arg(firstMs / 1000.0, 0, 'f', 1), failure);
        shot(w, QStringLiteral("ar02-read"));
    }
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-I01 a keyboard and a mouse at the tablet
// (Android 0.106.0, item 34) what a writer with a mouse and a keyboard does on a tablet, through Android's own input path
// (TestInput.java), each point placed by Android's numbers of the window (TestWindow.java): Ctrl and Shift with a click in the
// binder, the menu bar followed by the pointer, the line between two panes dragged, a text selected by a drag, and Android's Back,
// which closes a window as Escape does.
namespace {
// a point of a widget in the screen's pixels
QPoint screenAt(QWidget *c, const QPoint &local)
{
    const WinFacts f = windowFacts();
    QWidget *top = c->window();
    const qreal dpr = top->devicePixelRatioF();
    const QPoint at = c->mapTo(top, local);
    return QPoint(f.qt.x() + qRound(at.x() * dpr), f.qt.y() + qRound(at.y() * dpr));
}
QString moveTo(const QPoint &p) { return QStringLiteral("move %1 %2").arg(p.x()).arg(p.y()); }
} // namespace

void caseAI01()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project())
        return;
    if (w->smallInterface())
        if (QAction *full = action(w, QStringLiteral("smallChoiceFull")))
            full->trigger();
    settle(800);
    BinderPanel *bp = binderOf(w);
    BinderTree *tree = bp ? bp->tree() : nullptr;
    check(tree && tree->isVisible(), QStringLiteral("(the binder is shown)"));
    if (!tree) {
        dropWindow(w);
        return;
    }

    step(QStringLiteral("Ctrl and Shift with a click in the binder"));
    tree->expandAll();
    settle(400);
    QList<QModelIndex> rows;
    for (QModelIndex i = tree->model()->index(0, 0); i.isValid() && rows.size() < 6; i = tree->indexBelow(i))
        rows << i;
    const auto centre = [&](int r) { return screenAt(tree->viewport(), tree->visualRect(rows.value(r)).center()); };
    plat::droid::mouse({moveTo(centre(1)), QStringLiteral("click 1"), QStringLiteral("sleep 300"), QStringLiteral("keydown ctrl"),
                        moveTo(centre(3)), QStringLiteral("click 1"), QStringLiteral("keyup ctrl"), QStringLiteral("sleep 300")});
    settle(400);
    const int afterCtrl = int(tree->selectionModel()->selectedRows().size());
    check(afterCtrl == 2, QStringLiteral("Ctrl+click adds a second item to the selection"), QString::number(afterCtrl));
    plat::droid::mouse({moveTo(centre(1)), QStringLiteral("click 1"), QStringLiteral("sleep 300"), QStringLiteral("keydown shift"),
                        moveTo(centre(4)), QStringLiteral("click 1"), QStringLiteral("keyup shift"), QStringLiteral("sleep 300")});
    settle(400);
    const int afterShift = int(tree->selectionModel()->selectedRows().size());
    check(afterShift == 4, QStringLiteral("Shift+click selects every item between the two"), QString::number(afterShift));

    step(QStringLiteral("the menu bar follows the pointer"));
    QMenuBar *mb = w->menuBar();
    QAction *fileMenu = nullptr, *editMenu = nullptr;
    for (QAction *a : mb->actions()) {
        const QString t = a->text().remove(QLatin1Char('&'));
        if (t == QLatin1String("File"))
            fileMenu = a;
        else if (t == QLatin1String("Edit"))
            editMenu = a;
    }
    if (fileMenu && editMenu) {
        plat::droid::mouse({moveTo(screenAt(mb, mb->actionGeometry(fileMenu).center())), QStringLiteral("click 1"), QStringLiteral("sleep 600")});
        settle(400);
        QMenu *open = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        check(open && open->title().remove(QLatin1Char('&')) == QLatin1String("File"), QStringLiteral("a click on File opens its menu"),
              open ? open->title() : QStringLiteral("none"));
        plat::droid::mouse({moveTo(screenAt(mb, mb->actionGeometry(editMenu).center())), QStringLiteral("sleep 600")});
        settle(400);
        open = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        check(open && open->title().remove(QLatin1Char('&')) == QLatin1String("Edit"), QStringLiteral("the pointer over Edit opens Edit's menu in its place"),
              open ? open->title() : QStringLiteral("none"));
        plat::pressKeys({QStringLiteral("Escape"), QStringLiteral("Escape")});
        settle(500);
        check(!QApplication::activePopupWidget(), QStringLiteral("Escape closes the menus"));
    }

    step(QStringLiteral("the line between the binder and the editor dragged"));
    QSplitter *sp = w->paneSplitter();
    const int index = sp ? sp->indexOf(bp->parentWidget()) : -1;
    if (sp && index >= 0 && index + 1 < sp->count()) {
        QSplitterHandle *h = sp->handle(index + 1);
        const int before = bp->width();
        const QPoint from = screenAt(h, h->rect().center());
        const int dx = qRound(120 * w->devicePixelRatioF());
        plat::droid::mouse({moveTo(from), QStringLiteral("down 1"), QStringLiteral("sleep 200"), moveTo(from + QPoint(dx / 3, 0)), QStringLiteral("sleep 150"),
                            moveTo(from + QPoint(dx, 0)), QStringLiteral("sleep 300"), QStringLiteral("up 1"), QStringLiteral("sleep 300")});
        settle(600);
        check(qAbs(bp->width() - before - 120) <= 12, QStringLiteral("the binder is wider by as much as the line moved (%1 -> %2 px)").arg(before).arg(bp->width()));
    } else {
        check(false, QStringLiteral("(the line between the binder and the editor is found)"));
    }

    // (Android 0.109.2, found by A-P09) Qt for Android hands out what waits in the middle of showing a window, and goes on with the
    // window afterwards. A press that waited while a help text came closed the text, and the program ended there
    step(QStringLiteral("a press that waits at the very moment a help text comes"));
    TextEditor *text = showDoc(w, textItems(w->project()).value(2));
    if (QWindow *win = text ? w->windowHandle() : nullptr) {
        const QPointF local = text->viewport()->mapTo(w, QPoint(text->viewport()->width() / 2, 12));
        const QPointF at = local * win->devicePixelRatio(), global = win->mapToGlobal(local) * win->devicePixelRatio();
        const auto wait = [&](QEvent::Type t) {
            QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::AsynchronousDelivery>(win, at, global, t == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
                                                                                                  Qt::LeftButton, t);
        };
        int left = 0;
        for (int i = 0; i < 5; ++i) {
            wait(QEvent::MouseButtonPress);
            QToolTip::showText(w->mapToGlobal(QPoint(300, 200)), QStringLiteral("A help text, number %1").arg(i + 1), w);
            wait(QEvent::MouseButtonRelease);
            settle(500);
            for (const QWidget *t : QApplication::topLevelWidgets())
                left += t->inherits("QTipLabel") && t->isVisible();
            closeMenus();
        }
        check(true, QStringLiteral("the program goes on after five of them"));
        check(left == 0, QStringLiteral("and each help text has gone at its press"), QString::number(left));
    }

    // (Android 0.110.0, found by A-X07) the same with a submenu, which a timer opens: a click beside the menus, or Escape, that waited just
    // then closed them while the submenu was still being shown, and Qt went on with a submenu it no longer had: the program ended
    step(QStringLiteral("a click, or Escape, that waits at the very moment a submenu comes"));
    QAction *bar = nullptr, *row = nullptr;
    for (QAction *a : mb->actions())
        for (QAction *r : a->menu() ? a->menu()->actions() : QList<QAction *>())
            if (!row && r->isVisible() && r->isEnabled() && r->menu() && r->menu()->isEnabled() && !r->menu()->actions().isEmpty()) {
                bar = a;
                row = r;
            }
    check(row, QStringLiteral("(a menu with a submenu is found)"));
    if (QWindow *win = row ? w->windowHandle() : nullptr) {
        note(QStringLiteral("%1 > %2").arg(bar->text(), row->text()).remove(QLatin1Char('&')));
        const QPointF local(w->width() - 40, w->height() - 40);
        const QPointF at = local * win->devicePixelRatio(), global = win->mapToGlobal(local) * win->devicePixelRatio();
        using Way = QWindowSystemInterface::AsynchronousDelivery;
        int came = 0, clicked = 0, escaped = 0;
        for (int i = 0; i < 6; ++i) {
            const bool click = i % 2 == 0;
            mb->setActiveAction(bar);
            settle(600);
            if (!bar->menu()->isVisible())
                continue;
            if (click) {
                QWindowSystemInterface::handleMouseEvent<Way>(win, at, global, Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonPress);
                QWindowSystemInterface::handleMouseEvent<Way>(win, at, global, Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease);
            } else {
                QWindowSystemInterface::handleKeyEvent<Way>(nullptr, QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
                QWindowSystemInterface::handleKeyEvent<Way>(nullptr, QEvent::KeyRelease, Qt::Key_Escape, Qt::NoModifier);
            }
            bar->menu()->setActiveAction(row); // (opens the submenu at once)
            came += row->menu()->isVisible();
            settle(600);
            if (click)
                clicked += !row->menu()->isVisible() && !bar->menu()->isVisible();
            else
                escaped += !row->menu()->isVisible();
            closeMenus();
            settle(200);
        }
        check(true, QStringLiteral("the program goes on after six of them"));
        check(came == 6, QStringLiteral("the submenu came each time"), QString::number(came));
        check(clicked == 3, QStringLiteral("... and the click closed all menus afterwards"), QString::number(clicked));
        check(escaped == 3, QStringLiteral("... and Escape the submenu"), QString::number(escaped));
    }

    // (Android 0.109.2) the line takes a mouse that is pressed close beside it. With the editor split it took the upper third of the
    // lower header, too: a click there on the icon, the title or a button did nothing
    step(QStringLiteral("the lower header of a split editor, clicked at its upper edge"));
    if (QAction *split = action(w, QStringLiteral("splitH")))
        split->trigger();
    settle(900);
    QWidget *lower = nullptr;
    for (QWidget *x : w->findChildren<QWidget *>(QStringLiteral("editorHeader")))
        if (x->isVisible() && (!lower || x->mapToGlobal(QPoint()).y() > lower->mapToGlobal(QPoint()).y()))
            lower = x;
    QToolButton *icon = lower ? lower->findChild<QToolButton *>(QStringLiteral("headerIcon")) : nullptr;
    check(icon && icon->isVisible(), QStringLiteral("(the lower header is shown)"));
    if (icon && icon->isVisible()) {
        const int lineAt = lower->mapTo(w, QPoint()).y();
        QString menuThatCame;
        QTimer look; // (the menu holds the program until it is closed)
        QObject::connect(&look, &QTimer::timeout, w, [&] {
            if (QWidget *m = QApplication::activePopupWidget()) {
                menuThatCame = m->objectName();
                m->close();
            }
        });
        look.start(400);
        plat::droid::mouse({moveTo(screenAt(icon, QPoint(icon->width() / 2, 2))), QStringLiteral("sleep 300"), QStringLiteral("click 1"), QStringLiteral("sleep 900")});
        settle(900);
        look.stop();
        check(menuThatCame == QLatin1String("headerContextMenu"), QStringLiteral("a click at the upper edge of the lower header's icon opens its menu"),
              menuThatCame.isEmpty() ? QStringLiteral("no menu") : menuThatCame);
        check(lower->mapTo(w, QPoint()).y() == lineAt, QStringLiteral("the line above it stays where it is"));
    }
    if (QAction *one = action(w, QStringLiteral("noSplit")))
        one->trigger();
    settle(600);

    step(QStringLiteral("a text selected by a drag"));
    TextEditor *ed = showDoc(w, textItems(w->project()).value(2));
    if (ed) {
        ed->setPlainText(QStringLiteral("The first words of a line to select with the mouse.\nA second line."));
        settle(400);
        QTextCursor c(ed->document());
        c.setPosition(4);
        const QRect a = ed->cursorRect(c);
        c.setPosition(15);
        const QRect b = ed->cursorRect(c);
        // (Android 0.109.0) the drag in two parts, so that the detail says where the selection went: none while the button was
        // down, or one that the release took away (A-I01 found none in every full run)
        // (and what reached the editor: presses, moves with the left button and without it, and Qt's source of the events)
        struct Seen : QObject {
            int press = 0, leftMoves = 0, bareMoves = 0, release = 0;
            QStringList sources, trail;
            TextEditor *editor = nullptr;
            bool eventFilter(QObject *, QEvent *e) override
            {
                // (each event with its place and the cursor as it is when the event comes: the next line shows what the one
                // before did; input method events too)
                if (editor && trail.size() < 24
                    && (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonRelease
                        || e->type() == QEvent::InputMethod || e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut)) {
                    const QTextCursor c = editor->textCursor();
                    QString at = QString::number(int(e->type()));
                    if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonRelease) {
                        auto *m = static_cast<QMouseEvent *>(e);
                        at += QStringLiteral("@%1,%2 b%3").arg(m->position().x(), 0, 'f', 0).arg(m->position().y(), 0, 'f', 0).arg(int(m->buttons()));
                    }
                    trail << at + QStringLiteral(" c%1/%2").arg(c.anchor()).arg(c.position());
                }
                if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonRelease) {
                    auto *m = static_cast<QMouseEvent *>(e);
                    if (e->type() == QEvent::MouseButtonPress)
                        ++press;
                    else if (e->type() == QEvent::MouseButtonRelease)
                        ++release;
                    else if (m->buttons() & Qt::LeftButton)
                        ++leftMoves;
                    else
                        ++bareMoves;
                    const QString src = QString::number(int(m->source())) + QLatin1Char('/') + QString::number(int(m->pointingDevice() ? int(m->pointingDevice()->type()) : -1));
                    if (!sources.contains(src))
                        sources << src;
                }
                return false;
            }
        } seen;
        seen.editor = ed;
        ed->viewport()->installEventFilter(&seen);
        ed->installEventFilter(&seen);
        plat::droid::mouse({moveTo(screenAt(ed->viewport(), a.center())), QStringLiteral("down 1"), QStringLiteral("sleep 200"),
                            moveTo(screenAt(ed->viewport(), (a.center() + b.center()) / 2)), QStringLiteral("sleep 150"),
                            moveTo(screenAt(ed->viewport(), b.center())), QStringLiteral("sleep 300")});
        settle(300);
        const QString during = ed->textCursor().selectedText();
        const int at = ed->textCursor().position();
        const bool focus = ed->hasFocus();
        plat::droid::mouse({QStringLiteral("up 1"), QStringLiteral("sleep 300")});
        settle(500);
        ed->viewport()->removeEventFilter(&seen);
        ed->removeEventFilter(&seen);
        fact(QStringLiteral("A-I01 drag events"), QStringLiteral("%1 press, %2 moves with the left button, %3 without, %4 release; source/device %5; "
                                                                 "the ends in the viewport %6,%7 and %8,%9; trail: %10")
                                                      .arg(seen.press).arg(seen.leftMoves).arg(seen.bareMoves).arg(seen.release).arg(seen.sources.join(QLatin1String(", ")))
                                                      .arg(a.center().x()).arg(a.center().y()).arg(b.center().x()).arg(b.center().y())
                                                      .arg(seen.trail.join(QLatin1String(" | "))));
        const QString sel = ed->textCursor().selectedText();
        check(sel.contains(QLatin1String("first")), QStringLiteral("the drag selects the words between its ends"),
              QStringLiteral("after the release \"%1\"; with the button down \"%2\", the cursor at %3 (the ends at 4 and 15), %4; "
                             "the ends on the screen %5,%6 and %7,%8")
                  .arg(sel, during).arg(at).arg(focus ? QStringLiteral("the editor has the focus") : QStringLiteral("not the editor's focus"))
                  .arg(screenAt(ed->viewport(), a.center()).x()).arg(screenAt(ed->viewport(), a.center()).y())
                  .arg(screenAt(ed->viewport(), b.center()).x()).arg(screenAt(ed->viewport(), b.center()).y()));
    }

    step(QStringLiteral("Android's Back closes a window"));
    if (QAction *opt = action(w, QStringLiteral("options"))) {
        QTimer::singleShot(1500, [] { plat::pressKeys({QStringLiteral("Back")}); });
        QTimer::singleShot(8000, [] {   // (a window still open then: closed by the case, and the check fails)
            if (QWidget *m = QApplication::activeModalWidget())
                m->close();
        });
        QElapsedTimer t;
        t.start();
        opt->trigger();
        check(t.elapsed() < 7000, QStringLiteral("Back closes File > Options (%1 ms)").arg(t.elapsed()));
    }
    shot(w, QStringLiteral("ai01-end"));
    finishProject(w);
    dropWindow(w);
}

} // namespace cs
