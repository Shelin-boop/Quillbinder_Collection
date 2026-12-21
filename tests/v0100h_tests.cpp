// 0.100.0 (item 145): the official add-ons become parts of the program.
//
//  - The list of the parts (core/Addons: builtinIds, packaging/builtin-addons.txt, the add-on folders) and what stays an add-on
//    (0.108.0: no dictionary add-ons; English and German come from the system).
//  - Installing the parts from a program folder (addons::installBuiltin) as the update from 0.99.0 does it: an add-on of the same
//    id is replaced, its on/off state is kept, a part that is there in this or a newer version is not installed again, once per version.
//  - A part can be switched off (its content leaves the lists) and on again; it cannot be removed.
//  - The Add-on Manager: a section for the parts, ticks, no Remove for a part.
//  - tools/release-notes.py and tools/download-page.py list the right files; the packaging scripts name the parts.
// (xvfb-run -a ./qb_v0100h_tests /tmp/shots)
#include "core/Addons.h"
#include "core/AiCatalog.h"
#include "core/Paths.h"
#include "ui/AddonDialogs.h"
#include "ui/AiDownloads.h"
#include "ui/AppSettings.h"
#include "ui/Language.h"
#include "ui/OptionsDialog.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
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
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}
static void shot(QWidget *w, const QString &name)
{
    if (w && !outDir.isEmpty())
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

// a package of the kind the add-ons are: a manifest and one file under payload/, made by the project's own tool
static bool makePackage(const QString &work, const QString &id, const QString &name, const QString &version, const QString &payloadPath,
                        const QByteArray &payload, const QString &out, const QString &secondPath = QString())
{
    const QString stage = work + QStringLiteral("/stage-") + id + QLatin1Char('-') + version;
    QDir(stage).removeRecursively();
    QJsonObject m{{QStringLiteral("id"), id}, {QStringLiteral("name"), name}, {QStringLiteral("version"), version},
                  {QStringLiteral("description"), QStringLiteral("A test package.")}, {QStringLiteral("author"), QStringLiteral("Test")},
                  {QStringLiteral("minApp"), QStringLiteral("0.90.0")}};
    writeFile(stage + QStringLiteral("/manifest.json"), QJsonDocument(m).toJson());
    writeFile(stage + QStringLiteral("/payload/") + payloadPath, payload);
    if (!secondPath.isEmpty())
        writeFile(stage + QStringLiteral("/payload/") + secondPath, "SET UTF-8\n");
    QProcess p;
    p.start(QStringLiteral("python3"), {QStringLiteral("-I"), kSource + QStringLiteral("/tools/make-package.py"), QStringLiteral("addon"), stage, out});
    p.waitForFinished(60000);
    QDir(stage).removeRecursively();
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0 && QFileInfo::exists(out);
}

static QString runPython(const QStringList &args, int *code = nullptr)
{
    QProcess p;
    p.start(QStringLiteral("python3"), QStringList{QStringLiteral("-I")} + args);
    p.waitForFinished(60000);
    if (code)
        *code = p.exitCode();
    return QString::fromUtf8(p.readAllStandardOutput()) + QString::fromUtf8(p.readAllStandardError());
}

static QStringList lines(const QString &file)
{
    QStringList out;
    for (const QString &l : QString::fromUtf8(readAll(file)).split(QLatin1Char('\n')))
        if (!l.trimmed().isEmpty() && !l.startsWith(QLatin1Char('#')))
            out << l.trimmed();
    return out;
}

// answers the next modal window: the button with this standard role
static void answerModal(QMessageBox::StandardButton b, int afterMs = 50)
{
    QTimer::singleShot(afterMs, [b] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            if (QAbstractButton *btn = box->button(b))
                btn->click();
        } else {
            answerModal(b, 50);
        }
    });
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_DATA_DIR", (home.path() + QLatin1String("/appdata")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    const QString work = home.path() + QStringLiteral("/work");
    QDir().mkpath(work);
    QLocale::setDefault(QLocale::c());
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100hTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100hTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    theme::apply();

    // ---------------------------------------------------------------- the lists
    std::printf("---- the lists\n");
    {
        const QStringList file = lines(kSource + QStringLiteral("/packaging/builtin-addons.txt"));
        QStringList ids = addons::builtinIds();
        QStringList sortedFile = file, sortedIds = ids;
        sortedFile.sort();
        sortedIds.sort();
        check(ids.size() == 15 && ids.contains(QStringLiteral("tool-story-arc")) && sortedFile == sortedIds, QStringLiteral("the parts of the program: 15 including Story Arc Analyzer, the same in the code and in packaging/builtin-addons.txt"),
              file.join(QLatin1Char(' ')));
        bool folders = true;
        for (const QString &id : ids)
            folders = folders && QFileInfo::exists(kSource + QStringLiteral("/addons/") + id + QStringLiteral("/manifest.json"));
        check(folders, QStringLiteral("every part has its add-on folder (the packages are built from them)"));
        const bool stay = !addons::isBuiltin(QStringLiteral("media-extra-formats")) && !addons::isBuiltin(QStringLiteral("ai-engine"))
                          && !addons::isBuiltin(QStringLiteral("handwriting-engine")) && !addons::isBuiltin(QStringLiteral("transcription-model"));
        check(stay, QStringLiteral("what stays an add-on: the extra formats, the two engine packages, the transcription model"));
        // 0.108.0 (the user, 2026-12-17): English and German only: no dictionary add-on of another language is left
        check(QDir(kSource + QStringLiteral("/addons")).entryList({QStringLiteral("dictionary-*")}, QDir::Dirs).isEmpty(),
              QStringLiteral("no spelling dictionary add-ons any more (English and German come from the system)"));
    }

    // ---------------------------------------------------------------- the parts are installed from the program's folder
    std::printf("---- installing the parts (the update from 0.99.0)\n");
    const QString parts = work + QStringLiteral("/builtin-addons");
    {
        QDir().mkpath(parts);
        // the 0.99.0 state: Themes (1.0) and Scratch Pad (1.0) installed as add-ons, Themes switched off, a setting of Scratch Pad
        const QString old = work + QStringLiteral("/old");
        QDir().mkpath(old);
        const bool made = makePackage(work, QStringLiteral("themes-extra"), QStringLiteral("Extra Themes"), QStringLiteral("1.0"), QStringLiteral("themes/a.json"), "{}", old + QStringLiteral("/themes-1.0.qbpkg"))
                          && makePackage(work, QStringLiteral("tool-scratch-pad"), QStringLiteral("Scratch Pad"), QStringLiteral("1.0"), QStringLiteral("scripts/a.json"), "{}", old + QStringLiteral("/scratch-1.0.qbpkg"))
                          && makePackage(work, QStringLiteral("themes-extra"), QStringLiteral("Extra Themes"), QStringLiteral("2.0"), QStringLiteral("themes/a.json"), "{\"v\":2}", parts + QStringLiteral("/themes-extra.qbpkg"))
                          && makePackage(work, QStringLiteral("tool-scratch-pad"), QStringLiteral("Scratch Pad"), QStringLiteral("2.0"), QStringLiteral("scripts/a.json"), "{\"v\":2}", parts + QStringLiteral("/tool-scratch-pad.qbpkg"))
                          && makePackage(work, QStringLiteral("import-web"), QStringLiteral("Web Page Import"), QStringLiteral("2.0"), QStringLiteral("scripts/w.json"), "{}", parts + QStringLiteral("/import-web.qbpkg"))
                          && makePackage(work, QStringLiteral("tool-name-generator"), QStringLiteral("Name Generator"), QStringLiteral("1.0"), QStringLiteral("scripts/n.json"), "{}", parts + QStringLiteral("/tool-name-generator.qbpkg"));
        check(made, QStringLiteral("test packages made with tools/make-package.py"));
        QStringList log;
        QString err;
        bool restart = false;
        const bool a = addons::install(old + QStringLiteral("/themes-1.0.qbpkg"), &log, &err, &restart, addons::Unsigned::AllowAll)
                       && addons::install(old + QStringLiteral("/scratch-1.0.qbpkg"), &log, &err, &restart, addons::Unsigned::AllowAll);
        // an add-on the writer has of a newer version than the one in the program's folder
        makePackage(work, QStringLiteral("tool-name-generator"), QStringLiteral("Name Generator"), QStringLiteral("3.0"), QStringLiteral("scripts/n.json"), "{}", old + QStringLiteral("/names-3.0.qbpkg"));
        const bool b = addons::install(old + QStringLiteral("/names-3.0.qbpkg"), &log, &err, &restart, addons::Unsigned::AllowAll);
        addons::setEnabled(QStringLiteral("themes-extra"), false);
        QSettings st;
        st.setValue(QStringLiteral("scratch-pad/folder"), QStringLiteral("/somewhere"));
        st.sync();
        check(a && b && addons::installedAddons().size() == 3, QStringLiteral("the 0.99.0 state: three add-ons installed, one of them switched off"), err);

        qputenv("QB_BUILTIN_ADDONS", parts.toUtf8());
        check(addons::builtinFolders() == QStringList{parts}, QStringLiteral("the program's folder of parts (QB_BUILTIN_ADDONS names it for the checks)"));
        int count = 0;
        qint64 bytes = 0;
        check(addons::installBuiltinDue(parts, &count, &bytes) && count == 4 && bytes > 0, QStringLiteral("four parts are due at the first start of this version"));
        log.clear();
        err.clear();
        QStringList seen;
        const bool ok = addons::installBuiltin(parts, &log, &err, [&](int, int, const QString &name, qint64) { if (!name.isEmpty()) seen << name; });
        check(ok && seen.size() == 4, QStringLiteral("installBuiltin: all four, with a progress per part"), err + log.join(QLatin1Char('|')));
        QMap<QString, addons::Installed> by;
        for (const addons::Installed &i : addons::installedAddons())
            by.insert(i.manifest.id, i);
        check(by.value(QStringLiteral("themes-extra")).manifest.version == QLatin1String("2.0") && by.value(QStringLiteral("tool-scratch-pad")).manifest.version == QLatin1String("2.0"),
              QStringLiteral("an installed 0.99.0 add-on of the same id is replaced by the part"));
        check(!by.value(QStringLiteral("themes-extra")).enabled && by.value(QStringLiteral("tool-scratch-pad")).enabled,
              QStringLiteral("... the switched-off one stays switched off, the other stays on"));
        check(QSettings().value(QStringLiteral("scratch-pad/folder")).toString() == QLatin1String("/somewhere"), QStringLiteral("... its settings are kept"));
        check(by.value(QStringLiteral("import-web")).enabled && by.value(QStringLiteral("import-web")).builtIn && by.value(QStringLiteral("themes-extra")).builtIn,
              QStringLiteral("a part that was not installed before is installed, on, and marked as a part of the program"));
        // 0.100.0 (audit BUILTIN-10): an add-on from a file with a part's id never keeps the real part out, whatever its version
        check(by.value(QStringLiteral("tool-name-generator")).manifest.version == QLatin1String("1.0") && by.value(QStringLiteral("tool-name-generator")).builtIn,
              QStringLiteral("an add-on of a newer version than the part, installed from a file, is replaced by the part"));
        check(!addons::installBuiltinDue(parts) && !QDir(dataDir()).entryList({QStringLiteral("builtin-addons-installed-*")}, QDir::Files).isEmpty(),
              QStringLiteral("once per version: nothing is due after it, and the marker is written"));
        // twice: the marker removed (a second AppImage of this version), nothing is installed again
        for (const QString &f : QDir(dataDir()).entryList({QStringLiteral("builtin-addons-installed-*")}, QDir::Files))
            QFile::remove(dataDir() + QLatin1Char('/') + f);
        log.clear();
        const bool again = addons::installBuiltin(parts, &log, &err);
        int installedLines = 0, thereLines = 0;
        for (const QString &l : log) {
            installedLines += l.contains(QLatin1String("installed"));
            thereLines += l.contains(QLatin1String("there already"));
        }
        check(again && installedLines == 0 && thereLines == 4, QStringLiteral("a second run (second AppImage, same version): every part is there already, nothing is installed twice"),
              log.join(QLatin1Char('|')));
        check(addons::installedAddons().size() == 4, QStringLiteral("four add-ons in all, none twice"));

        // switched off and on; not removed
        QString why;
        check(addons::setEnabled(QStringLiteral("import-web"), false, &why), QStringLiteral("a part is switched off ..."), why);
        bool off = false;
        for (const addons::Installed &i : addons::installedAddons())
            if (i.manifest.id == QLatin1String("import-web"))
                off = !i.enabled;
        bool inDirs = false;
        for (const QString &d : addons::contentDirs(QStringLiteral("scripts")))
            inDirs = inDirs || d.contains(QLatin1String("/import-web/"));
        check(off && !inDirs, QStringLiteral("... and its content leaves the lists (contentDirs)"));
        addons::setEnabled(QStringLiteral("import-web"), true);
        bool back = false;
        for (const QString &d : addons::contentDirs(QStringLiteral("scripts")))
            back = back || d.contains(QLatin1String("/import-web/"));
        check(back, QStringLiteral("... and comes back when it is switched on"));
        QString removeErr;
        check(!addons::removeAddon(QStringLiteral("import-web"), &removeErr) && !removeErr.isEmpty() && QFileInfo::exists(addons::addonsRoot() + QStringLiteral("/import-web/manifest.json")),
              QStringLiteral("a part cannot be removed (it stays on disk)"), removeErr);
    }

    // ---------------------------------------------------------------- the Add-on Manager
    std::printf("---- the Add-on Manager\n");
    {
        makePackage(work, QStringLiteral("my-extra"), QStringLiteral("My Extra"), QStringLiteral("1.0"), QStringLiteral("scripts/m.json"), "{}", work + QStringLiteral("/my-extra.qbpkg"));
        QStringList log;
        QString err;
        bool restart = false;
        addons::install(work + QStringLiteral("/my-extra.qbpkg"), &log, &err, &restart, addons::Unsigned::AllowAll);
        AddonManagerDialog dlg;
        dlg.show();
        auto *list = dlg.findChild<QTreeWidget *>(QStringLiteral("addonList"));
        auto *partsTree = dlg.findChild<QTreeWidget *>(QStringLiteral("addonParts"));
        QStringList others, partNames;
        for (int i = 0; list && i < list->topLevelItemCount(); ++i)
            others << list->topLevelItem(i)->text(0);
        for (int i = 0; partsTree && i < partsTree->topLevelItemCount(); ++i)
            partNames << partsTree->topLevelItem(i)->text(0);
        check(others == QStringList{QStringLiteral("My Extra")}, QStringLiteral("the section \"Add-ons\" lists only the others"), others.join(QLatin1Char('|')));
        check(partNames.size() == 4 && partNames.contains(QStringLiteral("Scratch Pad")),
              QStringLiteral("the section for the parts lists the parts"), partNames.join(QLatin1Char('|')));
        bool ticks = partsTree != nullptr;
        for (int i = 0; partsTree && i < partsTree->topLevelItemCount(); ++i)
            ticks = ticks && (partsTree->topLevelItem(i)->flags() & Qt::ItemIsUserCheckable);
        check(ticks, QStringLiteral("each has a tick to switch it off"));
        QPushButton *remove = nullptr;
        for (QPushButton *b : dlg.findChildren<QPushButton *>())
            if (b->text() == QLatin1String("Remove Add-on"))
                remove = b;
        QTreeWidgetItem *scratch = nullptr;
        for (int i = 0; partsTree && i < partsTree->topLevelItemCount(); ++i)
            if (partsTree->topLevelItem(i)->text(0) == QLatin1String("Scratch Pad"))
                scratch = partsTree->topLevelItem(i);
        if (scratch)
            partsTree->setCurrentItem(scratch);
        const bool partRemovable = remove && remove->isEnabled();
        if (list && list->topLevelItemCount())
            list->setCurrentItem(list->topLevelItem(0));
        const bool otherRemovable = remove && remove->isEnabled();
        check(!partRemovable && otherRemovable, QStringLiteral("Remove is off for a part and on for another add-on"));
        if (scratch)
            scratch->setCheckState(0, Qt::Unchecked);
        bool nowOff = false;
        for (const addons::Installed &i : addons::installedAddons())
            if (i.manifest.id == QLatin1String("tool-scratch-pad"))
                nowOff = !i.enabled;
        check(nowOff, QStringLiteral("unticking a part switches it off"));
        if (scratch)
            scratch->setCheckState(0, Qt::Checked);
        shot(&dlg, QStringLiteral("addon-manager-sections"));
        dlg.close();
    }

    // ---------------------------------------------------------------- the tools and scripts
    std::printf("---- the release files and the scripts\n");
    {
        const QString dist = work + QStringLiteral("/dist");
        QDir().mkpath(dist);
        for (const QString &id : lines(kSource + QStringLiteral("/packaging/builtin-addons.txt")) + QStringList{QStringLiteral("media-extra-formats"), QStringLiteral("ai-engine"), QStringLiteral("handwriting-engine"), QStringLiteral("voice-engine"), QStringLiteral("transcription-model")})
            makePackage(work, id, id, QStringLiteral("1.0"), QStringLiteral("scripts/x.json"), "{}", dist + QLatin1Char('/') + id + QStringLiteral(".qbpkg"));
        writeFile(dist + QStringLiteral("/Quillbinder-9.9.9-x86_64.AppImage"), "x");
        writeFile(dist + QStringLiteral("/Quillbinder-9.9.9-full-x86_64.AppImage"), "x");
        int code = 0;
        const QString notes = runPython({kSource + QStringLiteral("/tools/release-notes.py"), dist}, &code);
        bool noParts = code == 0;
        for (const QString &id : addons::builtinIds())
            noParts = noParts && !notes.contains(id + QStringLiteral(".qbpkg"));
        check(noParts && notes.contains(QLatin1String("media-extra-formats.qbpkg")) && notes.contains(QLatin1String("ai-engine.qbpkg")),
              QStringLiteral("release-notes.py: no line for a part of the program, lines for the extra formats and the engine"), notes.left(300));
        check(notes.contains(QLatin1String("with its add-ons built in")) && notes.contains(QLatin1String("their spelling dictionaries come from your system"))
                  && !notes.contains(QLatin1String("dictionar(y|ies) of the program's languages are downloaded")),
              QStringLiteral("... and says that the add-ons are built in and English and German spelling comes from the system"));
        const QString size = work + QStringLiteral("/size");
        const QString sizeOut = runPython({kSource + QStringLiteral("/tools/full-addons-size.py"), dist, size}, &code);
        check(code == 0 && QFileInfo::exists(size) && sizeOut.contains(QLatin1String("(5 packages)")),
              QStringLiteral("full-addons-size.py: counts the extra formats and the engine packages (the small voices included) only (no part, no dictionary)"), sizeOut);
#ifdef Q_OS_WIN
        const QString build = QString::fromUtf8(readAll(kSource + QStringLiteral("/packaging/windows/win-ci.sh")));
        const QString start = QString::fromUtf8(readAll(kSource + QStringLiteral("/src/main.cpp")));
        check(build.contains(QLatin1String("packaging/builtin-addons.txt"))
                  && build.contains(QLatin1String("$DIST/builtin-addons"))
                  && build.contains(QLatin1String("$PARTS_DIR/$id.qbpkg")),
              QStringLiteral("Windows stages each built-in package beside the program"));
        check(build.contains(QLatin1String("cp -r \"$DIST\" full/")) && build.contains(QLatin1String("win-setup.sh \"$ver\" full/Quillbinder")),
              QStringLiteral("the full Windows installer carries the staged program and built-ins"));
        const auto install = start.indexOf(QLatin1String("qb::addons::installBuiltinDue"));
        const auto guard = start.lastIndexOf(QLatin1String("if (!selftest) {"), install);
        check(guard > 0 && install > guard && start.left(guard).contains(QLatin1String("--versions"))
                  && start.mid(guard, install - guard).contains(QLatin1String("qb::addons::builtinFolders()")),
              QStringLiteral("the Windows startup path excludes self-test from built-in installation"));
        check(build.contains(QLatin1String("is_part \"$pkg\" && continue")) && build.contains(QLatin1String("MISSING_PARTS")),
              QStringLiteral("the Windows package list separates parts and detects missing packages"));
#else
        const QString build = QString::fromUtf8(readAll(kSource + QStringLiteral("/packaging/linux/build-full-appimage.sh")));
        const QString builtinScript = QString::fromUtf8(readAll(kSource + QStringLiteral("/packaging/linux/build-builtin-appimage.sh")));
        const QString update = QString::fromUtf8(readAll(kSource + QStringLiteral("/packaging/linux/build-update.sh")));
        const QString wf = QString::fromUtf8(readAll(kSource + QStringLiteral("/.github/workflows/release.yml")));
        check(build.contains(QLatin1String("builtin-addons.txt")) && !build.contains(QLatin1String("dictionary-*")) && build.contains(QLatin1String("--install-builtin-folder"))
                  && builtinScript.contains(QLatin1String("--install-builtin-folder")) && builtinScript.contains(QLatin1String("usr/share/$APP_ID/builtin-addons"))
                  && update.contains(QLatin1String("--builtin")),
              QStringLiteral("the AppImage, full AppImage and update scripts carry and install the parts"));
        // 0.100.0 (the release's AppImage check): a call that only asks or checks (--version, --versions, --selftest, an install
        // by hand) runs the program as it is; only a real start installs the parts first
        check(builtinScript.contains(QLatin1String("--version|-v|--versions|--selftest|--help|-h|--install|--install-folder|--install-builtin-folder) ;;")),
              QStringLiteral("the start script installs the parts only on a real start, not for --version, --versions or --selftest"));
        // 0.100.1 (to-do 151): the full AppImage's start script the same, and as the AppImage's own program
        check(build.contains(QLatin1String("--version|-v|--versions|--selftest|--help|-h|--install|--install-folder|--install-builtin-folder) ;;"))
                  && build.contains(QLatin1String("QB_NO_UPDATES=1 \"\\$BIN\" --install-builtin-folder")),
              QStringLiteral("the full AppImage's start script installs the parts only on a real start, as the AppImage's own program"));
        check(wf.contains(QLatin1String("build-builtin-appimage.sh")) && wf.contains(QLatin1String("packaging/builtin-addons.txt")),
              QStringLiteral("release.yml builds the AppImage with the parts and does not publish their packages"));
#endif
        // the program update: make-package.py core --builtin
        const QString fake = work + QStringLiteral("/fake-binary");
        writeFile(fake, "#!/bin/sh\n");
        const QString core = work + QStringLiteral("/core.qbpkg");
        runPython({kSource + QStringLiteral("/tools/make-package.py"), QStringLiteral("core"), QStringLiteral("--binary"), fake, QStringLiteral("--version"), QStringLiteral("9.9.9"),
                   QStringLiteral("--runtime"), QStringLiteral("u2404-qt6.12-r2"), QStringLiteral("--builtin"), dist + QStringLiteral("/import-web.qbpkg"),
                   QStringLiteral("--builtin"), dist + QStringLiteral("/themes-extra.qbpkg"), core}, &code);
        const addons::PackageInfo info = addons::inspect(core);
        bool carries = false;
        for (const addons::FileEntry &f : info.manifest.files)
            carries = carries || f.path == QLatin1String("builtin-addons/import-web.qbpkg");
        check(code == 0 && carries && info.manifest.files.size() == 3, QStringLiteral("make-package.py core --builtin: the program update carries the parts as builtin-addons/<id>.qbpkg"));
    }

    std::printf("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
