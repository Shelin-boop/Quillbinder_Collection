// Scripted run for version 0.50: the release on the project page. The version and the
// project page; Help > Third-Party Licenses names, for every library, the file of the
// release "Third-party source code" that holds its source (tools/collect-licenses.py,
// tools/collect-sources.py); the media add-ons split in two: "Media Playback" 1.1 with an
// FFmpeg for free formats only, and "Extra Video and Audio Formats" with the full FFmpeg,
// used instead while it is installed and switched on; a file in a format the free set
// cannot decode says which formats and which add-on; the release text, the AppStream
// description, the release workflow. Saves screenshots into the folder given as first
// argument. Exit code = number of failed checks.
//
//   tools/get-ffmpeg.sh; packaging/linux/build-addons.sh build build/addons-dist
//   pulseaudio -D --exit-idle-time=-1     (any sound server; a null sink is enough)
//   QT_QPA_PLATFORM=offscreen ./qb_v050_tests /tmp/shots
//
// The run starts itself four more times (child runs, one FFmpeg per process): with Media
// Playback alone, with the extra formats installed, with them switched off, and removed.
#include "compile/PluginManager.h"
#include "core/Addons.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "import/FileImporter.h"
#include "media/MediaApi.h"
#include "ui/AppSettings.h"
#include "ui/EditorPane.h"
#include "ui/LicensesDialog.h"
#include "ui/MainWindow.h"
#include "ui/MediaPlayback.h"
#include "ui/MediaView.h"
#include "ui/Theme.h"

#include "AppInfo.h"
#include "qbtest_host.h"

#include <QVersionNumber>
#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QRegularExpression>
#include <QSplitter>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;

static int failures = 0;
static QString outDir;
static QString prefix; // child runs mark their lines
static const QString kSource = QStringLiteral(QB_TEST_SOURCE_DIR "/..");
static const QString kBuild = QStringLiteral(QB_TEST_BUILD_DIR);

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s%s  %s\n", qPrintable(prefix), ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(3000)));
    }
    std::fflush(stdout);
}

static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
}

static bool waitFor(const std::function<bool()> &cond, int ms = 6000)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (cond())
            return true;
        settle(40);
    }
    return cond();
}

static void shot(QWidget *w, const QString &name)
{
    settle(300);
    w->grab().save(outDir + QLatin1Char('/') + name + QLatin1String(".png"));
}

static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static QRgb centerPixel(QWidget *w)
{
    const QImage img = w ? w->grab().toImage() : QImage();
    return img.isNull() ? 0 : img.pixel(img.width() / 2, img.height() / 2);
}

static bool near(QRgb c, int r, int g, int b, int tol = 60)
{
    return qAbs(qRed(c) - r) <= tol && qAbs(qGreen(c) - g) <= tol && qAbs(qBlue(c) - b) <= tol;
}

static QString rgbText(QRgb c) { return QStringLiteral("rgb(%1,%2,%3)").arg(qRed(c)).arg(qGreen(c)).arg(qBlue(c)); }

static QWidget *videoWidget(MediaView *v) { return v ? v->findChild<QWidget *>(QStringLiteral("qbVideoView")) : nullptr; }

static bool mapsContain(const QString &text)
{
    QFile f(QStringLiteral("/proc/self/maps"));
    return f.open(QIODevice::ReadOnly) && QString::fromLocal8Bit(f.readAll()).contains(text);
}

// runs a command, returns its output (stdout and stderr) and puts its exit code in *rc
static QString run(const QString &program, const QStringList &args, int *rc = nullptr, const QString &dir = QString())
{
    if (qbtest::isPython(program))   // (Android 0.106.0, item 340: the tool on the test machine, tests/qbtest_host.h)
        return qbtest::hostRun(program, args, rc, 300000, QProcessEnvironment(), dir);
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    if (!dir.isEmpty())
        p.setWorkingDirectory(dir);
    p.start(program, args);
    if (!p.waitForFinished(300000)) {
        p.kill();
        if (rc)
            *rc = -1;
        return QStringLiteral("(did not finish)");
    }
    if (rc)
        *rc = p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
    return QString::fromUtf8(p.readAll());
}

// the files of a package (a ZIP file): via python, as the program's own reader is internal
static QString zipEntry(const QString &zip, const QString &entry)
{
    int rc = 0;
    const QString out = run(QStringLiteral("python3"), {QStringLiteral("-I"), QStringLiteral("-c"),
                                                         QStringLiteral("import sys,zipfile; sys.stdout.write(zipfile.ZipFile(sys.argv[1])"
                                                                        ".read(sys.argv[2]).decode('utf-8','replace'))"),
                                                         zip, entry},
                            &rc);
    return rc == 0 ? out : QString();
}

// ==================================================================== media fixture
struct Fixture {
    std::unique_ptr<QTemporaryDir> projects;
    MainWindow *w = nullptr;
    Project *proj = nullptr;
    EditorPane *pane0 = nullptr;
    QMap<QString, BinderItem *> media;
};

static bool setUp(Fixture &f, const QStringList &files)
{
    f.projects = std::make_unique<QTemporaryDir>();
    templates::Info blank;
    for (const auto &t : templates::all())
        if (t.id == QLatin1String("novel"))
            blank = t;
    QString err;
    auto p = templates::createProject(blank, f.projects->path(), QStringLiteral("Recordings"), &err);
    if (!p) {
        check(false, QStringLiteral("create project"), err);
        return false;
    }
    f.w = new MainWindow;
    f.w->move(0, 0);
    f.w->resize(1300, 900);
    f.w->show();
    f.w->activateWindow();
    (void)QTest::qWaitForWindowActive(f.w, 2000);
    if (!f.w->adoptProject(std::move(p))) {
        check(false, QStringLiteral("open project"));
        return false;
    }
    f.proj = f.w->project();
    settle(300);
    QStringList paths, warnings;
    for (const QString &n : files)
        paths << QStringLiteral(QB_TEST_SOURCE_DIR "/media/") + n;
    const QList<BinderItem *> imported = importer::importFiles(f.proj, paths, f.proj->research(), -1, &warnings);
    for (BinderItem *it : imported)
        for (const QString &n : files)
            if (QFileInfo(n).completeBaseName() == it->title && QFileInfo(n).suffix() == it->fileExt)
                f.media.insert(n, it);
    f.proj->model()->refreshAll();
    f.proj->save();
    auto *editorSplit = qobject_cast<QSplitter *>(f.w->findChild<EditorPane *>()->parentWidget());
    f.pane0 = editorSplit ? qobject_cast<EditorPane *>(editorSplit->widget(0)) : nullptr;
    const bool ok = f.pane0 && f.media.size() == files.size();
    if (!ok)
        check(false, QStringLiteral("media files imported"), warnings.join(QLatin1Char(' ')));
    return ok;
}

static bool install(const QString &pkg, const QString &what)
{
    QStringList log;
    QString err;
    bool restart = false;
    const bool ok = addons::install(pkg, &log, &err, &restart);
    check(ok, QStringLiteral("the add-on \"%1\" installs").arg(what), err);
    return ok;
}

// shows a file in the editor; true when it plays and its picture (if any) has the colour
static bool plays(Fixture &f, const QString &file, int r, int g, int b, bool video, QString *detail)
{
    MediaView *v = f.pane0->media();
    f.pane0->showItems({f.media.value(file)});
    if (!waitFor([&] { return v->isPlayable() || !v->playerError().isEmpty(); }, 8000)) {
        *detail = QStringLiteral("not loaded: %1").arg(v->playerError());
        return false;
    }
    v->play();
    QRgb c = 0;
    const bool ok = waitFor([&] {
        if (v->position() < 500)
            return false;
        if (!video)
            return true;
        c = centerPixel(videoWidget(v));
        return near(c, r, g, b);
    }, 8000);
    *detail = QStringLiteral("position %1, pixel %2, error \"%3\"").arg(v->position()).arg(rgbText(c), v->playerError());
    v->pause(false);
    settle(200);
    return ok;
}

// shows a file in the editor; returns the message under the player (empty: none shown)
static QString message(Fixture &f, const QString &file)
{
    MediaView *v = f.pane0->media();
    f.pane0->showItems({f.media.value(file)});
    waitFor([&] { return !v->playerError().isEmpty() || v->isPlayable(); }, 8000);
    settle(300);
    auto *msg = v->findChild<QLabel *>(QStringLiteral("mediaError"));
    return msg && msg->isVisible() ? msg->text() : QString();
}

static void initApp()
{
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.spellCheck = false;
    as.backupOnClose = false;
    as.smartQuotes = false;
    as.welcomeShown = true;
    as.mediaBackend = QStringLiteral("ffmpeg");
    as.save();
    theme::apply();
}

static const QString kExtraId = QStringLiteral("media-extra-formats");

// ==================================================================== child: Media Playback alone
static int runBase()
{
    prefix = QStringLiteral("[Media Playback alone] ");
    if (!install(kBuild + QStringLiteral("/addons-dist/media-playback.qbpkg"), QStringLiteral("Media Playback")))
        return failures;
    compile::PluginManager::instance().load();
    media::EngineInterface *e = playback::engine();
    check(e && e->version() == QLatin1String("2.1"), QStringLiteral("the media engine of Media Playback 2.1 is loaded"),
          e ? e->version() : QStringLiteral("none"));
    if (!e)
        return failures;
    {
        const QList<media::Backend> b = e->backends();
        check(!b.isEmpty() && b[0].id == QLatin1String("ffmpeg") && b[0].available
                  && b[0].note.contains(QLatin1String("free formats")) && b[0].note.contains(QLatin1String("Extra Video and Audio Formats")),
              QStringLiteral("the built-in decoding says it plays free formats and names the add-on for the others"),
              b.isEmpty() ? QString() : b[0].note);
    }
    Fixture f;
    if (!setUp(f, {QStringLiteral("tone.mp3"), QStringLiteral("tone.ogg"), QStringLiteral("blue.webm"), QStringLiteral("red.mp4"),
                   QStringLiteral("green.mkv")}))
        return failures + 1;
    QString d;
    check(plays(f, QStringLiteral("tone.mp3"), 0, 0, 0, false, &d), QStringLiteral("an MP3 file plays"), d);
    check(e->isStarted() && mapsContain(QStringLiteral("/media/lib/libavcodec.so.63"))
              && !mapsContain(QStringLiteral("/media-extra/lib/")) && e->description().contains(QLatin1String("free formats")),
          QStringLiteral("the add-on's own FFmpeg (free formats) is the one loaded"), e->description());
    check(plays(f, QStringLiteral("tone.ogg"), 0, 0, 0, false, &d), QStringLiteral("an Ogg Vorbis file plays"), d);
    check(plays(f, QStringLiteral("blue.webm"), 0, 0, 255, true, &d), QStringLiteral("a WebM video (VP9, Opus) plays: the picture is blue"), d);
    const QString mp4 = message(f, QStringLiteral("red.mp4"));
    shot(f.w, QStringLiteral("v050_mp4_without_extra_formats"));
    check(mp4.contains(QLatin1String("H.264")) && mp4.contains(QLatin1String("AAC"))
              && mp4.contains(QLatin1String("\"Extra Video and Audio Formats\"")) && !mp4.contains(QLatin1String("GStreamer")),
          QStringLiteral("an MP4 video (H.264, AAC) says which formats it uses and the add-on that plays them (0.80.0: no "
                         "GStreamer way any more)"), mp4);
    {
        MediaView *v = f.pane0->media();
        v->play();
        settle(800);
        check(v->position() == 0 && !v->isPlaying() && v->playerError() == mp4.section(QLatin1String(": "), 1),
              QStringLiteral("Play does nothing then, and the message stays"), QStringLiteral("position %1").arg(v->position()));
    }
    const QString mkv = message(f, QStringLiteral("green.mkv"));
    check(mp4.contains(QLatin1String("H.264 and AAC, formats licensed under patents")),
          QStringLiteral("two formats are named as formats (plural)"), mp4);
    check(mkv.contains(QLatin1String("MPEG-4 video, a format licensed under patents")) && !mkv.contains(QLatin1String("AAC")),
          QStringLiteral("a Matroska video in MPEG-4 Part 2 names that format only"), mkv);
    check(plays(f, QStringLiteral("tone.mp3"), 0, 0, 0, false, &d) && message(f, QStringLiteral("tone.mp3")).isEmpty(),
          QStringLiteral("after that, an MP3 file plays again and shows no message"), d);
    f.w->close();
    delete f.w;
    return failures;
}

// ==================================================================== child: with the extra formats
static int runExtra()
{
    prefix = QStringLiteral("[with the extra formats] ");
    const QString pkg = kBuild + QStringLiteral("/addons-dist/media-extra-formats.qbpkg");
    const addons::PackageInfo info = addons::inspect(pkg);
    check(info.isValid() && info.provides.join(QLatin1Char(' ')).contains(QLatin1String("licensed under patents")),
          QStringLiteral("the Add-on Manager says what the add-on brings"), info.provides.join(QLatin1String(", ")) + info.error);
    if (!install(pkg, QStringLiteral("Extra Video and Audio Formats")))
        return failures;
    compile::PluginManager::instance().load();
    media::EngineInterface *e = playback::engine();
    if (!e) {
        check(false, QStringLiteral("the media engine is loaded"));
        return failures;
    }
    const QList<media::Backend> b = e->backends();
    check(!b.isEmpty() && b[0].note.contains(QLatin1String("H.264")) && !b[0].note.contains(QLatin1String("free formats")),
          QStringLiteral("the built-in decoding now names H.264, H.265 and AAC"), b.isEmpty() ? QString() : b[0].note);
    Fixture f;
    if (!setUp(f, {QStringLiteral("red.mp4"), QStringLiteral("green.mkv"), QStringLiteral("tone.mp3")}))
        return failures + 1;
    QString d;
    check(plays(f, QStringLiteral("red.mp4"), 255, 0, 0, true, &d), QStringLiteral("the MP4 video (H.264, AAC) plays: the picture is red"), d);
    check(mapsContain(QStringLiteral("/media-extra/lib/libavcodec.so.63")) && !mapsContain(QStringLiteral("/media/lib/libavcodec.so.63"))
              && e->description().contains(QLatin1String("extra formats")),
          QStringLiteral("the full FFmpeg of \"Extra Video and Audio Formats\" is the one loaded"), e->description());
    check(plays(f, QStringLiteral("green.mkv"), 0, 128, 0, true, &d), QStringLiteral("the Matroska video (MPEG-4 Part 2) plays: the picture is green"), d);
    check(plays(f, QStringLiteral("tone.mp3"), 0, 0, 0, false, &d), QStringLiteral("an MP3 file plays as well"), d);
    shot(f.w, QStringLiteral("v050_mp3_with_extra_formats"));
    f.w->close();
    delete f.w;
    return failures;
}

// ==================================================================== child: switched off, then removed
static int runExtraGone(bool removed)
{
    prefix = removed ? QStringLiteral("[extra formats removed] ") : QStringLiteral("[extra formats switched off] ");
    compile::PluginManager::instance().load();
    media::EngineInterface *e = playback::engine();
    if (!e) {
        check(false, QStringLiteral("the media engine is loaded"));
        return failures;
    }
    Fixture f;
    if (!setUp(f, {QStringLiteral("red.mp4"), QStringLiteral("tone.mp3")}))
        return failures + 1;
    QString d;
    check(plays(f, QStringLiteral("tone.mp3"), 0, 0, 0, false, &d), QStringLiteral("an MP3 file plays"), d);
    check(mapsContain(QStringLiteral("/media/lib/libavcodec.so.63")) && !mapsContain(QStringLiteral("/media-extra/lib/")),
          QStringLiteral("Media Playback's own FFmpeg is loaded again"), e->description());
    const QString mp4 = message(f, QStringLiteral("red.mp4"));
    check(mp4.contains(QLatin1String("H.264")) && mp4.contains(QLatin1String("Extra Video and Audio Formats")),
          QStringLiteral("the MP4 video names its formats and the add-on again"), mp4);
    f.w->close();
    delete f.w;
    return failures;
}

static int runChild(const QString &mode, const QProcessEnvironment &env)
{
    QProcess p;
    p.setProcessEnvironment(env);
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(QCoreApplication::applicationFilePath(), {outDir, mode});
    if (!p.waitForFinished(240000)) {
        p.kill();
        check(false, QStringLiteral("child run %1 finished").arg(mode));
        return 1;
    }
    std::printf("%s", p.readAll().constData());
    std::fflush(stdout);
    return p.exitStatus() == QProcess::NormalExit ? p.exitCode() : 1;
}

static void setHome(const QString &home)
{
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home + QLatin1String("/data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home + QLatin1String("/run")).toUtf8());
    QDir().mkpath(home + QLatin1String("/run"));
    QFile::setPermissions(home + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

static QJsonObject licenseIndex()
{
    return QJsonDocument::fromJson(readAll(QStringLiteral(":/licenses/index.json"))).object();
}

static QString safeName(QString s) { return s.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]")), QStringLiteral("_")); }

int main(int argc, char **argv)
{
    const QString mode = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString();
    std::unique_ptr<QTemporaryDir> home;
    if (mode.isEmpty()) {
        home = std::make_unique<QTemporaryDir>();
        setHome(home->path());
    }
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_NO_WELCOME", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("Quillbinder"));
    QCoreApplication::setApplicationName(QStringLiteral("Quillbinder"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    initApp();
    if (mode == QLatin1String("--base"))
        return runBase();
    if (mode == QLatin1String("--extra"))
        return runExtra();
    if (mode == QLatin1String("--extra-off"))
        return runExtraGone(false);
    if (mode == QLatin1String("--extra-removed"))
        return runExtraGone(true);

    // ================================================================ version and project page
    // (0.60: the version itself is checked by qb_v060_tests; here: 0.50.0 or newer, with the label shown)
    check(QVersionNumber::fromString(QLatin1String(QB_APP_VERSION)) >= QVersionNumber(0, 50, 0)
              && QLatin1String(QB_APP_VERSION_SHOWN) == QLatin1String(sizeof(QB_APP_VERSION_LABEL) > 1 ? QB_APP_VERSION " " QB_APP_VERSION_LABEL : QB_APP_VERSION),
          QStringLiteral("the version is 0.50.0 or newer, shown with its label (\"%1\")").arg(QStringLiteral(QB_APP_VERSION_SHOWN)));
    check(QLatin1String(QB_APP_HOMEPAGE) == QLatin1String("https://github.com/Shelin-boop/Quillbinder_Collection")
              && QLatin1String(QB_SOURCES_URL) == QLatin1String("https://github.com/Shelin-boop/Quillbinder_Collection/releases/tag/third-party-sources"),
          QStringLiteral("the project page and its release with the third-party source code"), QStringLiteral(QB_SOURCES_URL));

    // ================================================================ the license list names the source files
    const QJsonObject index = licenseIndex();
    const QJsonArray comps = index.value(QStringLiteral("components")).toArray();
    // (Android 0.106.0, item 340, as on Windows) the APK's list (resources/licenses-android): no Ubuntu libraries and no AppImage runtime;
    // every entry names where its source is
    {
        QStringList bad;
        int withFile = 0;
        for (const QJsonValue &v : comps) {
            const QJsonObject c = v.toObject();
            if (!c.value(QStringLiteral("sourceFile")).toString().isEmpty())
                ++withFile;
            if (c.value(QStringLiteral("source")).toString().trimmed().isEmpty())
                bad << c.value(QStringLiteral("name")).toString();
        }
        check(comps.size() >= 40 && withFile >= 30 && bad.isEmpty(), QStringLiteral("Android's license list: every entry says where its source is"),
              QStringLiteral("%1 entries, %2 with a source file in the release, without a source: %3").arg(comps.size()).arg(withFile).arg(bad.join(QLatin1String(", "))));
    }
    {
        showThirdPartyLicenses(nullptr);
        settle(300);
        QDialog *dlg = nullptr;
        for (QWidget *w : QApplication::topLevelWidgets())
            if (w->objectName() == QLatin1String("licensesWindow") && w->isVisible())
                dlg = qobject_cast<QDialog *>(w);
        QLabel *intro = nullptr;
        if (dlg)
            for (QLabel *l : dlg->findChildren<QLabel *>())
                if (l->text().contains(QLatin1String("GNU General Public License")))
                    intro = l;
        auto *list = dlg ? dlg->findChild<QListWidget *>(QStringLiteral("licensesList")) : nullptr;
        auto *text = dlg ? dlg->findChild<QPlainTextEdit *>(QStringLiteral("licensesText")) : nullptr;
        QString qtText;
        if (list && text)
            for (int i = 0; i < list->count(); ++i)
                if (list->item(i)->text().startsWith(QLatin1String("Qt 6."))) {
                    list->setCurrentRow(i);
                    settle(100);
                    qtText = text->toPlainText();
                }
        if (dlg)
            dlg->resize(1100, 720);
        if (dlg)
            shot(dlg, QStringLiteral("v050_licenses_qt6_base"));
        check(intro && intro->openExternalLinks() && intro->text().contains(QLatin1String(QB_SOURCES_URL))
                  && intro->text().contains(QLatin1String("Third-party source code")),
              QStringLiteral("the licenses window links to the release \"Third-party source code\""), intro ? intro->text() : QString());
        check(qtText.contains(QLatin1String("Source: " QB_SOURCES_URL ", file qt-everywhere-src-" QT_VERSION_STR ".tar.xz"))
                  && qtText.contains(QLatin1String("download.qt.io")),
              QStringLiteral("Qt's entry names its source file in that release and the Qt Project's download page"), qtText.left(600));
        if (dlg)
            dlg->close();
        settle(100);
    }

    // ================================================================ the scripts behind it
    const QString tools = kSource + QStringLiteral("/tools/");
// (the AppImage's sources and this Ubuntu system's versions: Linux's; Windows' list is made by collect-licenses-windows.py, Android's by
// packaging/android/collect-licenses-android.py, and release-android.yml gathers its sources)

    // ================================================================ the two media add-ons
    // (Android 0.106.0, item 340) Android's part Media Playback (packaging/android/android-media.sh, which the APK carries): its plug-in and
    // player; Qt Multimedia, its FFmpeg backend and FFmpeg are the APK's own, and the tablet's own decoders play H.264, AAC and the like, so
    // there is no add-on with extra formats on Android. Playing is m11's and the system test's (A-M01) there.
    {
        const QString base = kBuild + QStringLiteral("/addons-dist/media-playback.qbpkg");
        const addons::PackageInfo b = addons::inspect(base);
        QStringList bf;
        for (const addons::FileEntry &fe : b.manifest.files)
            bf << fe.path;
        check(b.isValid() && b.manifest.version == QLatin1String("2.1") && b.manifest.platform == QLatin1String("android-x86_64")
                  && QFileInfo(base).size() < 30LL * 1024 * 1024,
              QStringLiteral("Android: Media Playback 2.1 is a valid package for the tablet below the 30 MiB delivery limit"),
              QStringLiteral("%1 %2 %3, %4 bytes").arg(b.manifest.version, b.manifest.platform, b.error).arg(QFileInfo(base).size()));
        bool noFFmpeg = true;
        for (const QString &f : std::as_const(bf))
            noFFmpeg = noFFmpeg && !f.contains(QLatin1String("libav"));
        check(bf.contains(QStringLiteral("plugins/libqb-media.so")) && bf.contains(QStringLiteral("media/libqb-media-impl.so")) && noFFmpeg,
              QStringLiteral("Android: the part holds its plug-in and player only (FFmpeg and Qt Multimedia are the APK's)"), bf.join(QLatin1String(", ")));
        const QString bReadme = zipEntry(base, QStringLiteral("payload/media/licenses/README.txt"));
        check(!bReadme.isEmpty() && bReadme.contains(QLatin1String("Qt Multimedia")),
              QStringLiteral("Android: the part's licence note says what it holds and where Qt Multimedia comes from"), bReadme.left(500));
    }

    // ================================================================ release text, workflow, descriptions
    {
        // (Android 0.106.0, item 340, as on Windows) Android's release: release-android.yml (started by hand, from main, with the gate of a
        // clean system test and suites run of the same source) and the README's Android line; the AppImage's text, its AppStream description
        // and release.yml are Linux's
        const QString wf = QString::fromUtf8(readAll(kSource + QStringLiteral("/.github/workflows/release-android.yml")));
        // (Android 0.109.1, items 386 and 403: the gate is tools/release-gate.py on the branches ci/android-st and ci/android-suites, a full
        // run of every case on Android 16, or its failed cases passed again alone on the same source; suite relgate checks the gate itself)
        check(wf.contains(QLatin1String("workflow_dispatch"))
                  && wf.contains(QLatin1String("release-gate.py --full gate/android-st/FULL --reruns gate/android-st/RERUNS --kind system "
                                               "--need profile=full --need apis=36"))
                  && wf.contains(QLatin1String("contents: read")) && wf.contains(QLatin1String("start-apk")),
              QStringLiteral("Android: the release workflow builds, needs a clean system test of the same source, starts its signed APK and publishes"));
        // (Android 0.109.0, the user 2026-12-19) Linux is the master line and Android follows, started by hand: the release needs no
        // Linux release of the same first two numbers, and its text names none
        check(!wf.contains(QLatin1String("linux-tag")) && !wf.contains(QLatin1String("LINUX_TAG"))
                  && !wf.contains(QLatin1String("needs a published Linux version"))
                  && wf.contains(QLatin1String("share a project when the\"")),
              QStringLiteral("Android: the release needs no Linux release, and its text says when a tablet and a computer share a project"));
        // (Android 0.109.0, the user 2026-12-19) the workflows start by hand only: a suites run started so writes android-suites, where the
        // release's gate reads the suites (it wrote android-st, the system test's, so no suites result ever reached the gate)
        const QString st = QString::fromUtf8(readAll(kSource + QStringLiteral("/.github/workflows/android-system-test.yml")));
        check(wf.contains(QLatin1String("release-gate.py --full gate/android-suites/FULL --reruns gate/android-suites/RERUNS --kind suites"))
                  && st.contains(QLatin1String("[ \"$GITHUB_EVENT_NAME\" = workflow_dispatch ] && [ \"$kind\" = suites ]; then REL=android-suites; fi"))
                  && st.contains(QLatin1String("rel: ${{ steps.plan.outputs.rel }}")) && st.contains(QLatin1String("REL: ${{ needs.build.outputs.rel }}")),
              QStringLiteral("Android: a suites run started by hand writes android-suites, where the release's gate reads it"));
        // (Android 0.109.0) the kind is chosen at the start, in all three jobs, so the suites and the system test run on one source tree
        check(st.contains(QLatin1String("options: [suites, system]")) && st.count(QLatin1String("name: A start by hand runs what it was started for")) == 3
                  && st.contains(QLatin1String("|| inputs.kind == 'suites') && 'android-suites' || 'android-st'")),
              QStringLiteral("Android: a run started by hand does the kind chosen at its start, in its own queue, whatever the run file says"));
        // (Android 0.109.0, items 354, 355 and 404) no second build: the release takes the APK the fast build made in its release form
        // on this source tree and started on an emulated tablet, checked by its SHA-256; no package signing, no engine files
        const QString fast = QString::fromUtf8(readAll(kSource + QStringLiteral("/.github/workflows/android.yml")));
        check(fast.contains(QLatin1String("QB_ANDROID_RELEASE: ${{ inputs.release && '1' || '0' }}"))
                  && fast.count(QLatin1String("release=${{ inputs.release && 'yes' || 'no' }}")) == 2
                  && wf.contains(QLatin1String("for need in status=done result=ok release=yes"))
                  && wf.contains(QLatin1String("emulator=started, ran through all steps")) && wf.contains(QLatin1String("is not the file the fast build made"))
                  && !wf.contains(QLatin1String("sign-packages")) && !wf.contains(QLatin1String("android-ci.sh results")),
              QStringLiteral("Android: the release signs and publishes the tested APK of the fast build, with no second build and no packages"));
        const QString readme = QString::fromUtf8(readAll(kSource + QStringLiteral("/README.md")));
        const QString label = QStringLiteral(QB_APP_VERSION_LABEL);
        check(readme.contains(QLatin1String("## Download"))
                  && readme.contains(QStringLiteral("Quillbinder-%1%2-android-arm64.apk").arg(QLatin1String(QB_APP_VERSION), label.isEmpty() ? QString() : QLatin1Char('-') + label))
                  && readme.contains(QLatin1String("releases/tag/third-party-sources")),
              QStringLiteral("Android: README names this version's APK (%1) and where the sources are").arg(label));
    }
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
