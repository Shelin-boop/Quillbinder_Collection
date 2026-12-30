// 0.114.0 (point 5): the cleanup of the options and menus from the time when the AI engines and other parts were add-ons to download
// (xvfb-run -a ./qb_v0114o_tests /tmp/shots; exit code = number of failed checks):
//  - the engines are parts of the program: a missing or damaged one is put back from the program's own files, without a connection; the
//    line about it on the pages is seen only while there is something to say, and has no button; what the writer switched off stays off;
//  - one place for the models and voices: the list in File > Options > General > AI Models (Download, From Folder, Remove), and one line
//    with one button on the page of each function (ui/AiDownloadRow.*);
//  - the Add-on Manager: the parts with their ticks, and the add-ons by others; old program updates are removed and not taken any more;
//  - the menus: no Install Update or Add-on, no Transcription Model in the writing tools, Show Format Bar only under Toolbars;
//  - the texts: no word of what is gone, in the program, the manuals, the guide and the welcome project.
#include "AppInfo.h"
#include "core/Addons.h"
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/Launcher.h"
#include "core/Platform.h"
#include "core/Project.h"
#include "core/ReadAloud.h"
#include "ui/AddonDialogs.h"
#include "ui/AiDownloadRow.h"
#include "ui/AiDownloads.h"
#include "ui/AiEngineBar.h"
#include "ui/AiModelList.h"
#include "ui/AppSettings.h"
#include "ui/CrashDialogs.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"
#include "ui/Theme.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLibrary>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>
#include <cstdio>
#include <functional>

using namespace qb;

static int failures = 0;
static QString outDir;
static const QString kSource = QStringLiteral(QB_TEST_SOURCE_DIR);

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s%s\n", ok ? "PASS" : "FAIL", what.toUtf8().constData(), ok || detail.isEmpty() ? "" : (" [" + detail + "]").toUtf8().constData());
    std::fflush(stdout);
    failures += !ok;
}
static bool waitFor(const std::function<bool()> &done, int ms = 15000) { return QTest::qWaitFor(done, ms); }
static void shot(QWidget *w, const QString &name)
{
    if (w)
        w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png"));
}
static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(data);
}

// (Windows: "python3" can be the Store's empty alias, which only opens the Store; as WindowsDistribution.h)
static QString python()
{
    const QString found = QStandardPaths::findExecutable(QStringLiteral("python"));
    return found.isEmpty() ? QStringLiteral("python3") : found;
}

// a package as the program carries them, made by the project's own tool
static bool makePackage(const QString &work, const QString &id, const QString &name, const QString &version, const QMap<QString, QByteArray> &payload, const QString &out)
{
    const QString stage = work + QStringLiteral("/stage-") + id + QLatin1Char('-') + version;
    QDir(stage).removeRecursively();
    const QJsonObject m{{"id", id}, {"name", name}, {"version", version}, {"description", "A package of the checks."}, {"author", "Test"}, {"minApp", "0.90.0"}};
    writeFile(stage + QStringLiteral("/manifest.json"), QJsonDocument(m).toJson());
    for (auto it = payload.begin(); it != payload.end(); ++it)
        writeFile(stage + QStringLiteral("/payload/") + it.key(), it.value());
    QDir().mkpath(QFileInfo(out).absolutePath());
    QFile::remove(out);
    QProcess p;
    p.start(python(), {QStringLiteral("-I"), kSource + QStringLiteral("/tools/make-package.py"), QStringLiteral("addon"), QStringLiteral("--platform"), platform::packagePlatform(), stage, out});
    p.waitForFinished(60000);
    QDir(stage).removeRecursively();
    return p.exitCode() == 0 && QFileInfo::exists(out);
}

static QString installed(const QString &id, const QString &file) { return addons::addonsRoot() + QLatin1Char('/') + id + QLatin1Char('/') + file; }
static bool isOn(const QString &id)
{
    for (const addons::Installed &a : addons::installedAddons())
        if (a.manifest.id == id)
            return a.enabled;
    return false;
}
static QString versionOf(const QString &id)
{
    for (const addons::Installed &a : addons::installedAddons())
        if (a.manifest.id == id)
            return a.manifest.version;
    return QString();
}

// ================================================================ the engines
static void engines(const QString &work)
{
    std::printf("---- the engines are parts of the program\n");
    const QString own = work + QStringLiteral("/full-addons");
    const QByteArray lib("not a real library, only a file"), lib2("a newer file of the same part, longer than the first");
    check(addons::bundledIds().contains(QStringLiteral("ai-engine")) && addons::bundledIds().contains(QStringLiteral("handwriting-engine"))
              && addons::bundledIds().contains(QStringLiteral("voice-engine")),
          QStringLiteral("the three engines are named as parts of the program"), addons::bundledIds().join(QLatin1Char(' ')));

    // a copy of the program that has no folder of packages (a build of one's own): nothing is missing, nothing is tried
    qunsetenv("QB_BUNDLED_ADDONS");
    check(addons::bundledFolder().isEmpty() && addons::bundledMissing().isEmpty() && addons::bundledDue().isEmpty(), QStringLiteral("a program without its own packages looks for none"));
    {
        AiEngineBar bar(QStringLiteral("ai-engine"));
        bar.show();
        check(!bar.stateText().isEmpty() && bar.isVisible() && bar.findChildren<QAbstractButton *>().isEmpty(),
              QStringLiteral("... the line about the engine says that it is missing, and has no button"), bar.stateText());
    }

    // (the files' names say nothing: Windows has "ai-engine-windows.qbpkg")
    check(makePackage(work, QStringLiteral("ai-engine"), QStringLiteral("AI Engine"), QStringLiteral("1.4"), {{QStringLiteral("engine/lib/libqbai.so"), lib}}, own + QStringLiteral("/ai-engine-linux.qbpkg"))
              && makePackage(work, QStringLiteral("handwriting-engine"), QStringLiteral("Handwriting Engine"), QStringLiteral("1.0"), {{QStringLiteral("engine/lib/libonnxruntime.so"), lib}}, own + QStringLiteral("/x.qbpkg")),
          QStringLiteral("(two packages of the program's folder)"));
    qputenv("QB_BUNDLED_ADDONS", own.toUtf8());
    const QStringList two{QStringLiteral("ai-engine"), QStringLiteral("handwriting-engine")};
    check(addons::bundledMissing() == two && addons::bundledDue() == two, QStringLiteral("what the program carries and does not have installed is missing"), addons::bundledMissing().join(QLatin1Char(' ')));
    QStringList log;
    QString error;
    check(addons::putBundledBack(two, &log, &error) && addons::bundledMissing().isEmpty() && readAll(installed(QStringLiteral("ai-engine"), QStringLiteral("engine/lib/libqbai.so"))) == lib,
          QStringLiteral("they are put back from the program's own files"), error);
    check(addons::isPart(QStringLiteral("ai-engine")) && !addons::removeAddon(QStringLiteral("ai-engine"), &error) && !error.isEmpty() && addons::isIntact(QStringLiteral("ai-engine")),
          QStringLiteral("an engine is a part: it can be switched off, but not removed"), error);

    // damaged: a file cut off, a file gone; and what the writer switched off stays off
    addons::setEnabled(QStringLiteral("ai-engine"), false);
    writeFile(installed(QStringLiteral("ai-engine"), QStringLiteral("engine/lib/libqbai.so")), "cut");
    QFile::remove(installed(QStringLiteral("handwriting-engine"), QStringLiteral("engine/lib/libonnxruntime.so")));
    check(addons::bundledMissing() == two, QStringLiteral("a file that is cut off and a file that is gone are seen (the program looks at each start)"));
    check(addons::repairParts(&log, &error) && addons::bundledMissing().isEmpty() && readAll(installed(QStringLiteral("ai-engine"), QStringLiteral("engine/lib/libqbai.so"))) == lib,
          QStringLiteral("Repair Parts puts the engines back, too"), error);
    check(!isOn(QStringLiteral("ai-engine")) && isOn(QStringLiteral("handwriting-engine")), QStringLiteral("... and an engine that was switched off stays off"));
    {
        AiEngineBar bar(QStringLiteral("ai-engine"));
        bar.show();
        check(bar.stateText().contains(QLatin1String("switched off")) && bar.stateText().contains(QLatin1String("Add-on Manager")), QStringLiteral("the line about an engine that is off names the place of its tick"), bar.stateText());
        shot(&bar, QStringLiteral("engine-off"));
    }
    addons::setEnabled(QStringLiteral("ai-engine"), true);
    {
        QWidget page;
        AiEngineBar bar(QStringLiteral("ai-engine"), &page);
        page.show();
        bar.refresh();
        check(bar.stateText().isEmpty() && !bar.isVisible(), QStringLiteral("an engine in order: no line about it"), bar.stateText());
    }

    // a page that finds its engine gone puts it back by itself, and asks no server
    QDir(addons::addonsRoot() + QStringLiteral("/ai-engine")).removeRecursively();
    {
        AiEngineBar bar(QStringLiteral("ai-engine"));
        QSignalSpy changed(&bar, &AiEngineBar::changed);
        bar.show();
        check(waitFor([&] { return addons::bundledMissing().isEmpty() && !changed.isEmpty(); }) && bar.stateText().isEmpty() && !AiDownloads::instance().hasNetwork(),
              QStringLiteral("a page whose engine is gone gets it back by itself, without a connection"), bar.stateText());
    }

    // the way from 0.113: the same version is left alone, a newer one replaces it, the switched-off state stays
    addons::setEnabled(QStringLiteral("handwriting-engine"), false);
    const QDateTime before = QFileInfo(installed(QStringLiteral("ai-engine"), QStringLiteral("engine/lib/libqbai.so"))).lastModified();
    check(makePackage(work, QStringLiteral("handwriting-engine"), QStringLiteral("Handwriting Engine"), QStringLiteral("1.1"), {{QStringLiteral("engine/lib/libonnxruntime.so"), lib2}}, own + QStringLiteral("/x.qbpkg")),
          QStringLiteral("(a newer handwriting engine)"));
    log.clear();
    QTest::qWait(20);
    check(addons::installBundled(own, &log, &error, {}) && QFileInfo(installed(QStringLiteral("ai-engine"), QStringLiteral("engine/lib/libqbai.so"))).lastModified() == before
              && log.join(QLatin1Char(' ')).contains(QLatin1String("AI Engine")),
          QStringLiteral("a new version of the program with the same engine leaves it as it is"), log.join(QLatin1String(" | ")) + error);
    check(versionOf(QStringLiteral("handwriting-engine")) == QLatin1String("1.1") && readAll(installed(QStringLiteral("handwriting-engine"), QStringLiteral("engine/lib/libonnxruntime.so"))) == lib2
              && !isOn(QStringLiteral("handwriting-engine")),
          QStringLiteral("... and a newer engine replaces the old one, still switched off"), versionOf(QStringLiteral("handwriting-engine")));
    addons::setEnabled(QStringLiteral("handwriting-engine"), true);

    // a package that cannot be read: said, tried at two starts, then only by Repair Parts
    const QByteArray good = readAll(own + QStringLiteral("/ai-engine-linux.qbpkg"));
    QDir(addons::addonsRoot() + QStringLiteral("/ai-engine")).removeRecursively();
    writeFile(own + QStringLiteral("/ai-engine-linux.qbpkg"), good.left(good.size() - 40));
    const bool stillNamed = !addons::bundledPackage(QStringLiteral("ai-engine")).isEmpty();
    if (stillNamed) {
        QString e1, e2;
        const bool first = addons::putBundledBack({QStringLiteral("ai-engine")}, &log, &e1);
        const bool again = !addons::bundledDue().isEmpty();
        const bool second = addons::putBundledBack({QStringLiteral("ai-engine")}, &log, &e2);
        check(!first && !second && !e1.isEmpty() && again && addons::bundledDue().isEmpty() && !addons::bundledMissing().isEmpty(),
              QStringLiteral("a package that is damaged itself: the reason is told, and it is not tried at every start"), e1);
    } else {
        check(addons::bundledDue().isEmpty(), QStringLiteral("a package that cannot be read at all is not tried at the start"));
    }
    writeFile(own + QStringLiteral("/ai-engine-linux.qbpkg"), good);
    error.clear();
    check(addons::repairParts(&log, &error) && addons::bundledMissing().isEmpty(), QStringLiteral("... Repair Parts tries it again"), error);
}

// ================================================================ Windows: a part whose library is loaded
// Windows lets nobody replace a loaded library, or move the folder it lies in: "Repair Parts" says so, changes nothing, and the next
// start repairs the part, before a library of it is loaded
static void partInUse(const QString &work)
{
    std::printf("---- a part that is in use\n");
    const QString own = work + QStringLiteral("/full-addons-used"), id = QStringLiteral("voice-engine");
    // (a real library that nothing else in this process has loaded from there)
    const QByteArray real = readAll(QDir::fromNativeSeparators(qEnvironmentVariable("SystemRoot")) + QStringLiteral("/System32/version.dll"));
    const QString dll = QStringLiteral("engine/lib/qbused.dll"), note = QStringLiteral("engine/licenses/README.txt");
    check(real.size() > 1000 && makePackage(work, id, QStringLiteral("Small Voices Engine"), QStringLiteral("1.0"), {{dll, real}, {note, "the license"}}, own + QStringLiteral("/voice-engine-windows.qbpkg")),
          QStringLiteral("(a package with a real library)"), QString::number(real.size()));
    qputenv("QB_BUNDLED_ADDONS", own.toUtf8());
    QStringList log;
    QString error;
    check(addons::putBundledBack({id}, &log, &error) && addons::isIntact(id), QStringLiteral("(it is installed)"), error);
    QLibrary lib(installed(id, dll));
    check(!platform::isLoadedFile(installed(id, dll)) && lib.load() && platform::isLoadedFile(installed(id, dll)), QStringLiteral("a library that is loaded is known as such"), lib.errorString());
    QFile::remove(installed(id, note));
    for (int i = 1; i <= 3; ++i) {
        error.clear();
        const bool ok = i == 1 ? addons::repairParts(&log, &error) : addons::putBundledBack({id}, &log, &error);
        check(!ok && error.contains(QLatin1String("next start")) && error.contains(QLatin1String("Small Voices Engine")) && readAll(installed(id, dll)) == real
                  && QDir(addons::addonsRoot()).entryList({id + QStringLiteral("*")}, QDir::Dirs).size() == 1,
              QStringLiteral("a part in use (try %1): the message names it and the next start, nothing of it is moved").arg(i), error);
    }
    check(addons::bundledDue().contains(id), QStringLiteral("... and that counts as no failure: the next start repairs it"));
    lib.unload();
    error.clear();
    check(addons::putBundledBack(addons::bundledDue(), &log, &error) && addons::isIntact(id), QStringLiteral("the next start, with nothing loaded yet: it is repaired"), error);
    QDir(addons::addonsRoot() + QLatin1Char('/') + id).removeRecursively();
    qputenv("QB_BUNDLED_ADDONS", (work + QStringLiteral("/full-addons")).toUtf8());
}

// ================================================================ old program updates
static void oldUpdates(const QString &work, const char *program)
{
    std::printf("---- updates of the old kind\n");
    Q_UNUSED(program)
    // (the installed program is known by the packages beside it; a build of one's own has none)
    const QByteArray packages = qgetenv("QB_BUNDLED_ADDONS");
    qunsetenv("QB_BUNDLED_ADDONS");
    const QString core = addons::coreRoot();
    auto make = [&core](const QString &v) { writeFile(core + QLatin1Char('/') + v + QStringLiteral("/manifest.json"), "{}"); writeFile(core + QLatin1Char('/') + v + QStringLiteral("/quillbinder"), "x"); };
    for (const QString &v : {QStringLiteral("0.101.0"), QStringLiteral("0.106.2"), QStringLiteral("99.0.0")})
        make(v);
    writeFile(core + QStringLiteral("/my notes/manifest.json"), "{}");   // (not a version's folder)
    // this process is the plain build: it leaves everything alone
    check(addons::pruneOldVersions().isEmpty() && QFileInfo::exists(core + QStringLiteral("/0.101.0/quillbinder")), QStringLiteral("a build of one's own removes no version"));
    // the same as the installed program sees it: a process of its own, with its packages
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QB_BUNDLED_ADDONS"), QString::fromUtf8(packages));
    env.insert(QStringLiteral("QB_V0114O_PRUNE"), QStringLiteral("1"));
    p.setProcessEnvironment(env);
    p.start(QCoreApplication::applicationFilePath(), {});
    p.waitForFinished(30000);
    const QString said = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    check(said == QLatin1String("0.101.0 0.106.2") && !QFileInfo::exists(core + QStringLiteral("/0.101.0")) && !QFileInfo::exists(core + QStringLiteral("/0.106.2"))
              && QFileInfo::exists(core + QStringLiteral("/99.0.0/quillbinder")) && QFileInfo::exists(core + QStringLiteral("/my notes/manifest.json")),
          QStringLiteral("the installed program removes the old updates up to its own version, and nothing else"), said);
    QDir(core).removeRecursively();
    qputenv("QB_BUNDLED_ADDONS", packages);
}

// ================================================================ the Add-on Manager
static void manager(const QString &work)
{
    std::printf("---- the Add-on Manager\n");
    AddonManagerDialog dlg;
    dlg.show();
    QTest::qWait(50);
    QStringList buttons, texts;
    for (const QPushButton *b : dlg.findChildren<QPushButton *>())
        if (b->isVisible())
            buttons << b->text();
    for (const QLabel *l : dlg.findChildren<QLabel *>())
        texts << l->text();
    check(buttons.size() == 3 && dlg.findChild<QPushButton *>(QStringLiteral("addonInstallFile"))->isVisible() && dlg.findChild<QPushButton *>(QStringLiteral("repairParts"))->isEnabled(),
          QStringLiteral("three buttons: Install From File, Repair Parts, Close"), buttons.join(QLatin1String(" | ")));
    check(!texts.join(QLatin1Char('|')).contains(QLatin1String("Program version")) && !buttons.join(QLatin1Char('|')).contains(QLatin1String("Folder")),
          QStringLiteral("no section about versions of the program, no Open Folder"));
    auto *parts = dlg.findChild<QTreeWidget *>(QStringLiteral("addonParts"));
    QStringList names;
    for (int i = 0; parts && i < parts->topLevelItemCount(); ++i)
        names << parts->topLevelItem(i)->text(0);
    check(names.contains(QStringLiteral("AI Engine")) && names.contains(QStringLiteral("Handwriting Engine")), QStringLiteral("the engines are among the parts, with a tick each"), names.join(QLatin1String(", ")));
    auto *others = dlg.findChild<QWidget *>(QStringLiteral("addonOthers"));
    check(others && !others->isVisible(), QStringLiteral("without an add-on by somebody else there is no list for them"));
    shot(&dlg, QStringLiteral("addon-manager"));

    // an add-on by somebody else is installed from its file as before
    const QString file = work + QStringLiteral("/their-names.qbpkg");
    check(makePackage(work, QStringLiteral("their-names"), QStringLiteral("Their Names"), QStringLiteral("1.0"), {{QStringLiteral("names/n.json"), "{}"}}, file), QStringLiteral("(an add-on by somebody else)"));
    QString asked;
    QTimer::singleShot(300, [&asked] {
        for (QWidget *t : QApplication::topLevelWidgets())
            if (auto *d = qobject_cast<QDialog *>(t); d && d->isVisible() && d->windowTitle().startsWith(QLatin1String("Install"))) {
                for (const QLabel *l : d->findChildren<QLabel *>())
                    asked += l->text() + QLatin1Char(' ');
                shot(d, QStringLiteral("install-from-file"));
                for (QPushButton *b : d->findChildren<QPushButton *>())
                    if (b->text() == QLatin1String("Install")) {
                        b->click();
                        break;
                    }
            }
        QTimer::singleShot(500, [] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                for (QAbstractButton *b : box->buttons())
                    if (box->buttonRole(b) == QMessageBox::RejectRole || box->buttons().size() == 1) {
                        b->click();
                        return;
                    }
            }
        });
    });
    const bool did = runInstallPackage(&dlg, file);
    check(did && isOn(QStringLiteral("their-names")) && asked.contains(QLatin1String("Not signed")), QStringLiteral("Install From File installs it, after the question that names who signed it"), asked.left(200));
    AddonManagerDialog now;
    now.show();
    auto *list = now.findChild<QTreeWidget *>(QStringLiteral("addonList"));
    auto *remove = now.findChild<QPushButton *>(QStringLiteral("addonRemove"));
    check(now.findChild<QWidget *>(QStringLiteral("addonOthers"))->isVisible() && list && list->topLevelItemCount() == 1 && list->topLevelItem(0)->text(0) == QLatin1String("Their Names"),
          QStringLiteral("then the manager has the list of the add-ons by others"));
    if (list && list->topLevelItemCount())
        list->setCurrentItem(list->topLevelItem(0));
    check(remove && remove->isEnabled(), QStringLiteral("... and it can be removed"));
    shot(&now, QStringLiteral("addon-manager-others"));
    addons::removeAddon(QStringLiteral("their-names"), nullptr);
}

// ================================================================ one line on the page of a function
static void theLine(const QString &work)
{
    std::printf("---- one line with one button, and the list\n");
    const QString source = work + QStringLiteral("/models");
    qputenv("QB_AI_MODEL_SOURCE", source.toUtf8());
    AiDownloadRow row;
    row.setModels({QStringLiteral("t-asr"), QStringLiteral("t-words")});
    row.setText(QStringLiteral("The page's words"));
    row.show();
    auto *get = row.findChild<QPushButton *>(QStringLiteral("aiRowDownload"));
    auto *cancel = row.findChild<QPushButton *>(QStringLiteral("aiRowCancel"));
    auto *bar = row.findChild<QProgressBar *>(QStringLiteral("aiRowProgress"));
    check(get && get->isVisible() && get->isEnabled() && cancel && !cancel->isVisible() && bar && !bar->isVisible() && row.missing().size() == 2 && row.text() == QLatin1String("The page's words"),
          QStringLiteral("a page whose models are missing: its own words and one button"), get ? get->text() : QString());
    // the first download fails (no such file): said in the line, nothing opens, the button is there again
    get->click();
    check(waitFor([&] { return !AiDownloads::instance().busy() && !row.message().isEmpty() && get->isVisible(); }) && row.missing().size() == 2,
          QStringLiteral("a download that fails says why in the page itself, and Download is there again"), row.message());
    writeFile(source + QStringLiteral("/t-asr--m.bin"), QByteArray(50000, 'a'));
    writeFile(source + QStringLiteral("/t-words--w.bin"), QByteArray(20000, 'w'));
    QSignalSpy changed(&row, &AiDownloadRow::changed);
    get->click();
    check(waitFor([&] { return row.missing().isEmpty() && !AiDownloads::instance().busy(); }) && !get->isVisible() && !changed.isEmpty(),
          QStringLiteral("one click fetches everything the page needs, one after the other"), row.message());

    AiModelList list({});
    list.setConfirmRemove(false);
    list.resize(900, 560);
    list.show();
    check(list.modelIds().contains(QStringLiteral("t-voices")) && list.rowText(QStringLiteral("t-asr"), 5) == QLatin1String("Downloaded"),
          QStringLiteral("the list has the models and the voices"), list.modelIds().join(QLatin1Char(' ')));
    shot(&list, QStringLiteral("model-list"));
    list.selectModel(QStringLiteral("t-asr"));
    list.findChild<QPushButton *>(QStringLiteral("aiWindowRemove"))->click();
    check(!ai::isInstalled(*ai::Catalog::builtIn().model(QStringLiteral("t-asr"))) && waitFor([&] { return row.missing().size() == 1 && get->isVisible(); }),
          QStringLiteral("Remove in the list: the page of the function offers the download again"));
    // From Folder: the files of a computer with a connection, checked
    QTemporaryDir usb;
    list.importSelected(usb.path());
    check(waitFor([&] { return !list.isBusy(); }) && !list.message().isEmpty() && !ai::isInstalled(*ai::Catalog::builtIn().model(QStringLiteral("t-asr"))),
          QStringLiteral("From Folder with an empty folder says what is missing"), list.message());
    writeFile(usb.filePath(QStringLiteral("t-asr--m.bin")), QByteArray(50000, 'x'));
    list.importSelected(usb.path());
    check(waitFor([&] { return !list.isBusy(); }) && !ai::isInstalled(*ai::Catalog::builtIn().model(QStringLiteral("t-asr"))) && QFileInfo::exists(usb.filePath(QStringLiteral("t-asr--m.bin"))),
          QStringLiteral("... a file that is not the right one is refused, and stays where it is"), list.message());
    writeFile(usb.filePath(QStringLiteral("t-asr--m.bin")), QByteArray(50000, 'a'));
    list.importSelected(usb.path());
    check(waitFor([&] { return !list.isBusy(); }) && ai::isInstalled(*ai::Catalog::builtIn().model(QStringLiteral("t-asr"))) && QFileInfo::exists(usb.filePath(QStringLiteral("t-asr--m.bin"))),
          QStringLiteral("... the right one is copied and checked"), list.message());

    // voices: Remove says that Read Aloud fetches them again by itself, and takes the unpacked sound files along
    writeFile(ai::modelDir(QStringLiteral("t-voices")) + QStringLiteral("/v.zip"), QByteArray(10, 'v'));
    writeFile(readaloud::voicesDir(QStringLiteral("en")) + QStringLiteral("/female1-neutral.wav"), QByteArray(10, 'v'));
    list.refresh();
    list.selectModel(QStringLiteral("t-voices"));
    list.setConfirmRemove(true);
    QString text;
    QTimer::singleShot(200, [&text] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            text = box->text();
            box->button(QMessageBox::Yes)->click();
        }
    });
    list.findChild<QPushButton *>(QStringLiteral("aiWindowRemove"))->click();
    check(text.contains(QLatin1String("by itself")) && !QFileInfo::exists(readaloud::voicesDir(QStringLiteral("en"))) && !QFileInfo::exists(ai::modelDir(QStringLiteral("t-voices"))),
          QStringLiteral("the voices of a language can be removed; the question says that Read Aloud fetches them again"), text);
}

// ================================================================ the options and the menus
static QString plain(QString t) { return t.remove(QLatin1Char('&')).remove(QChar(0x2026)); }

static void windowParts()
{
    std::printf("---- the options and the menus\n");
    {
        OptionsDialog dlg;
        dlg.resize(1000, 760);
        dlg.show();
        dlg.showSection(OptionsDialog::SGeneral, QStringLiteral("AI Models"));
        QTest::qWait(100);
        auto *list = dlg.findChild<AiModelList *>(QStringLiteral("aiModelList"));
        check(list && list->isVisible() && !list->isWindow(), QStringLiteral("File > Options > General > AI Models holds the list itself"));
        shot(&dlg, QStringLiteral("options-ai-models"));
        QStringList gone;
        static const QStringList words{QStringLiteral("Download Window"), QStringLiteral("All Models"), QStringLiteral("Install the Engine"), QStringLiteral("Install Again"), QStringLiteral("Install from File")};
        for (const QAbstractButton *b : dlg.findChildren<QAbstractButton *>())
            for (const QString &w : words)
                if (b->text().contains(w))
                    gone << b->text();
        check(gone.isEmpty(), QStringLiteral("no page has a button that opens a window for the models or installs an engine"), gone.join(QLatin1String(" | ")));
        check(!dlg.pageNames(OptionsDialog::SExtras).contains(QStringLiteral("Add-ons and Plugins")), QStringLiteral("no page Add-ons and Plugins under Extras"), dlg.pageNames(OptionsDialog::SExtras).join(QLatin1String(", ")));
        auto *decoding = dlg.findChild<QComboBox *>(QStringLiteral("mediaBackend"));
        dlg.showSection(OptionsDialog::SBehaviors, QStringLiteral("Playback"));
        QTest::qWait(50);
        check(!decoding || !decoding->isVisible(), QStringLiteral("Playback has no menu Decoding where there is one way to decode"));
        shot(&dlg, QStringLiteral("options-playback"));
        // opened from elsewhere while the options are open: the same window turns to the page, no second one lies behind it
        const auto count = [] {
            int n = 0;
            for (QWidget *w : QApplication::topLevelWidgets())
                n += w->isVisible();
            return n;
        };
        const int before = count();
        OptionsDialog::showAiModels(nullptr, QStringLiteral("t-words"));
        check(count() == before && list && list->isVisible() && list->selectedModel() == QLatin1String("t-words"), QStringLiteral("a page that names a model turns the open options to it: no second window"));
        dlg.showSection(OptionsDialog::SGeneral, QStringLiteral("Handwriting"));
        QTest::qWait(50);
        shot(&dlg, QStringLiteral("options-handwriting"));
        dlg.reject();
    }
    const QString info = sysinfo::text(nullptr);
    check(info.contains(QLatin1String("Compile formats")) && info.contains(QLatin1String("Plug-in folders")), QStringLiteral("System Information has what the page Add-ons and Plugins told"), info.right(600));

    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QTest::qWait(300);
    // every entry of the menu bar with its path
    QStringList all;
    std::function<void(QMenu *, const QString &)> walk = [&](QMenu *m, const QString &path) {
        QMetaObject::invokeMethod(m, "aboutToShow", Qt::DirectConnection);
        for (QAction *a : m->actions()) {
            if (a->isSeparator() || !a->isVisible())
                continue;
            const QString here = path + QStringLiteral(" > ") + plain(a->text());
            if (a->menu())
                walk(a->menu(), here);
            else
                all << here;
        }
    };
    for (QAction *a : w.menuBar()->actions())
        if (a->menu())
            walk(a->menu(), plain(a->text()));
    QStringList bars, wrong;
    for (const QString &p : std::as_const(all)) {
        if (p.endsWith(QLatin1String("Show Format Bar")))
            bars << p;
        if (p.contains(QLatin1String("Install Update")) || p.contains(QLatin1String("Transcription Model")) || p.contains(QLatin1String("Move Old Backups")))
            wrong << p;
    }
    check(all.size() > 150 && wrong.isEmpty(), QStringLiteral("no Install Update or Add-on, no Transcription Model, no Move Old Backups without old backups"), wrong.join(QLatin1String(" | ")));
    check(bars == QStringList{QStringLiteral("View > Toolbars > Show Format Bar")}, QStringLiteral("Show Format Bar has one place: View > Toolbars"), bars.join(QLatin1String(" | ")));
    w.close();
}

// ================================================================ the texts
static void texts()
{
    std::printf("---- the texts\n");
    // words of what is gone; in the program's texts and in what the writer reads
    static const QStringList english{QStringLiteral("eleven languages"), QStringLiteral("Install Update or Add-on"), QStringLiteral("Manage Add-ons"), QStringLiteral("install the add-on"), QStringLiteral("installed via add-on"),
                                     QStringLiteral("Install the Engine"), QStringLiteral("Install Again"), QStringLiteral("Download Window..."), QStringLiteral("All Models..."), QStringLiteral("All AI Models"), QStringLiteral("the download window")};
    static const QStringList german{QStringLiteral("elf Sprachen"), QStringLiteral("Aktualisierung oder Erweiterung installieren")};
    QStringList bad;
    auto look = [&bad](const QString &where, const QString &text, const QStringList &words) {
        for (const QString &w : words)
            if (text.contains(w, Qt::CaseInsensitive))
                bad << where + QStringLiteral(": ") + w;
    };
    // the program's own texts are the source texts of its translation files (nothing vanished is kept there)
    static const QRegularExpression source(QStringLiteral("<source>(.*?)</source>"), QRegularExpression::DotMatchesEverythingOption);
    int count = 0;
    for (const QString &f : {QStringLiteral("translations/quillbinder_de.ts"), QStringLiteral("addons/translation-proofreading/source/translations/tp_de.ts")}) {
        const QString ts = QString::fromUtf8(readAll(kSource + QLatin1Char('/') + f));
        for (auto it = source.globalMatch(ts); it.hasNext(); ++count)
            look(f, it.next().captured(1), english);
        look(f, ts, german);
    }
    check(count > 4000 && bad.isEmpty(), QStringLiteral("no text of the program names what is gone"), QString::number(count) + QLatin1Char(' ') + bad.join(QLatin1String(" | ")));
    bad.clear();
    QStringList files{QStringLiteral("docs/manual.md"), QStringLiteral("docs/quick-start.md"), QStringLiteral("docs/i18n/de/manual.md"), QStringLiteral("docs/i18n/de/quick-start.md")};
    for (QDirIterator it(kSource + QStringLiteral("/resources/welcome"), {QStringLiteral("*.md")}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();)
        files << it.next().mid(kSource.size() + 1);
    int read = 0;
    for (const QString &f : std::as_const(files)) {
        const QString t = QString::fromUtf8(readAll(kSource + QLatin1Char('/') + f));
        read += t.size() > 500;
        look(f, t, english + german);
    }
    check(read >= 4 && bad.isEmpty(), QStringLiteral("... nor do the manual, the quick start and the welcome project, in both languages"), bad.join(QLatin1String(" | ")));
}

int main(int argc, char **argv)
{
    qputenv("LC_ALL", "C.UTF-8");
    for (const char *proxy : {"http_proxy", "https_proxy", "HTTP_PROXY", "HTTPS_PROXY", "all_proxy", "ALL_PROXY"})
        qunsetenv(proxy);
    const bool pruneOnly = qEnvironmentVariableIsSet("QB_V0114O_PRUNE");
    QTemporaryDir home;
    if (!pruneOnly) {
        qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
        qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
        qputenv("QB_DATA_DIR", (home.path() + QLatin1String("/appdata")).toUtf8());
        qputenv("QB_NO_UPDATE_CHECK", "1");
        qputenv("QB_LANGUAGE", "en");
        qunsetenv("APPDIR");
    }
    QLocale::setDefault(QLocale::c());
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0114oTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0114oTest"));
    const QString work = home.path() + QStringLiteral("/work");
    QDir().mkpath(work);
    // a small catalog: a speech model, a word list, a pack of voices (it is read once)
    if (!pruneOnly) {
        auto model = [](const char *id, const char *kind, const char *file, char fill, int size) {
            const QByteArray data(size, fill);
            return QJsonObject{{"id", id}, {"title", QString::fromLatin1(id).toUpper()}, {"kinds", QJsonArray{kind}}, {"engine", QLatin1String(kind) == QLatin1String("asr") ? "whisper" : ""},
                               {"languages", QJsonArray{"en"}}, {"memoryMB", 10}, {"sizeMB", 1}, {"model", file}, {"license", "MIT"}, {"release", "models-1"}, {"summary", "A model of the checks."},
                               {"files", QJsonArray{QJsonObject{{"name", file}, {"asset", QString::fromLatin1(id) + QStringLiteral("--") + QLatin1String(file)}, {"size", size},
                                                                {"sha256", QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex())}}}}};
        };
        const QJsonArray models{model("t-asr", "asr", "m.bin", 'a', 50000), model("t-words", "wordlist", "w.bin", 'w', 20000), model("t-voices", "voicepack", "v.zip", 'v', 10)};
        writeFile(work + QStringLiteral("/catalog.json"), QJsonDocument(QJsonObject{{"format", 1}, {"models", models}}).toJson());
        qputenv("QB_AI_CATALOG", (work + QStringLiteral("/catalog.json")).toUtf8());
    }
    QApplication app(argc, argv);
    if (pruneOnly) {
        std::printf("%s\n", addons::pruneOldVersions().join(QLatin1Char(' ')).toUtf8().constData());
        return 0;
    }
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    AppSettings::instance().load();
    theme::apply();

    engines(work);
    partInUse(work);
    oldUpdates(work, argv[0]);
    manager(work);
    theLine(work);
    windowParts();
    texts();
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
