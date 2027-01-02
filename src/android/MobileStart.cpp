#include "android/Mobile.h"

#include "compile/PluginManager.h"
#include "core/Addons.h"
#include "core/ModelMemory.h"
#include "core/Paths.h"
#include "core/Project.h"
#include "core/StoryBoard.h"
#include "ui/AppSettings.h"
#include "ui/KeyboardLayout.h"
#include "ui/MainWindow.h"
#include "ui/MindMapDoc.h"
#include "ui/SpellChecker.h"
#include "ui/StoryWindow.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QInputMethod>
#include <QLocale>
#include <QLoggingCategory>
#include <QSettings>
#include <QSslSocket>

// The start of the program on a tablet (2026-11-14): what the Linux program gets from its system or from its add-on
// packages comes out of the APK here.
//  - Spelling: Linux uses the system's dictionaries, Windows a folder beside the program. An APK is no folder: the
//    dictionary files are in its assets and are copied once into the program's data folder, where the spelling
//    checker looks anyway.
//  - Saving: Android puts an app away without asking and may end it there at any time. The project is saved in full
//    at that moment, as the Linux program does on the way to another program.
//  - Commands that cannot work in an APK are taken out of the menus.
// The shared folders (MobileFiles.cpp) are settled from here too.

namespace qb {
namespace mobile {

namespace {

Q_LOGGING_CATEGORY(lcStart, "qb.tablet", QtInfoMsg)

} // namespace

QString spellLanguageFor(const QString &locale)
{
    static const QStringList have{QStringLiteral("de_DE"), QStringLiteral("de_AT"), QStringLiteral("de_CH"),
                                  QStringLiteral("en_GB"), QStringLiteral("en_US")};
    if (have.contains(locale))
        return locale;
    if (locale.startsWith(QLatin1String("de_")) || locale == QLatin1String("de"))
        return QStringLiteral("de_DE");
    if (locale.startsWith(QLatin1String("en_")) || locale == QLatin1String("en"))
        return QStringLiteral("en_GB");
    return {};
}

int copyDictionaries(const QString &from, const QString &to)
{
    const QFileInfoList files = QDir(from).entryInfoList({QStringLiteral("*.aff"), QStringLiteral("*.dic")}, QDir::Files);
    if (files.isEmpty())
        return 0;
    if (!QDir().mkpath(to))
        return -1;
    int copied = 0;
    bool failed = false;
    for (const QFileInfo &fi : files) {
        const QString target = to + QLatin1Char('/') + fi.fileName();
        const QFileInfo there(target);
        if (there.exists() && there.size() == fi.size())
            continue;
        // through a file of another name: a copy that is cut off never counts as a dictionary
        const QString part = target + QStringLiteral(".part");
        QFile::remove(part);
        if (!QFile::copy(fi.filePath(), part)) {
            failed = true;
            continue;
        }
        QFile::setPermissions(part, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
        QFile::remove(target);
        if (!QFile::rename(part, target)) {
            QFile::remove(part);
            failed = true;
            continue;
        }
        ++copied;
    }
    return failed ? -1 : copied;
}

bool saveAllNow(QMainWindow *window)
{
    auto *main = qobject_cast<MainWindow *>(window);
    Project *project = main ? main->project() : nullptr;
    if (!project)
        return true;
    main->keepRevisionNotes(); // (Android 0.116.0: a note that is just being typed)
    story::StoryWindow::keepTyped(project);
    QString boardError, storyError, error;
    const bool boards = mindmaps::saveAll(project, &boardError);
    story::Board *notes = story::Board::existing(project); // (who appears where, plot notes, dates)
    const bool noted = !notes || notes->flush(&storyError);
    bool saved = project->save(&error);
    if (!boards) {
        saved = false;
        error = error.isEmpty() ? boardError : error + QLatin1Char('\n') + boardError;
    }
    if (!noted) {
        saved = false;
        error = error.isEmpty() ? storyError : error + QLatin1Char('\n') + storyError;
    }
    // (Android 0.111.0) a shared project: its Live Sync service keeps what was saved in its own files (the outbox) until another device
    // has it. Android may end the program without a word from now on, so the service has it before this function ends
    if (saved)
        saved = main->handOverToLiveSync(&error, 3000);
    if (!saved)
        emit project->saveFailed(error); // (the window's own notice and its retries)
    return saved;
}

namespace {

// Dictionaries out of the APK, and at the very first start the tablet's language for the spelling.
void spellingAtStart()
{
    const QString to = dataDir() + QStringLiteral("/dictionaries");
    const int copied = copyDictionaries(QStringLiteral("assets:/dictionaries"), to);
    AppSettings &s = AppSettings::instance();
    QSettings st;
    const QStringList have = SpellChecker::instance().availableLanguages();
    if (!have.isEmpty() && !st.value(QStringLiteral("android/spellLanguageChosen")).toBool()) {
        const QString wanted = spellLanguageFor(QLocale::system().name());
        if (!wanted.isEmpty() && have.contains(wanted) && wanted != s.spellLanguage) {
            s.spellLanguage = wanted;
            s.save();
        }
        st.setValue(QStringLiteral("android/spellLanguageChosen"), true);
    }
    if (copied != 0 || SpellChecker::instance().language().isEmpty())
        SpellChecker::instance().setLanguage(s.spellLanguage); // (it looked before the files were there)
    qCInfo(lcStart, "tablet: dictionaries %s (%d copied now), languages %s, spelling in %s",
           copied < 0 ? "COULD NOT BE COPIED" : "in place", qMax(0, copied), qPrintable(have.join(QLatin1Char(' '))),
           qPrintable(SpellChecker::instance().language()));
}

} // namespace

int installFullAddons(const QString &from)
{
    const QFileInfoList packages = QDir(from).entryInfoList({QStringLiteral("*.qbpkg")}, QDir::Files, QDir::Name);
    if (packages.isEmpty())
        return 0;
    // once per APK (addons::installBundled keeps its mark in the data folder): nothing to copy after that. (Up to 0.113.0 the name asked
    // for here was the mark's of before Android 0.100.0, without the APK's stamp: every start copied all the engines and threw them away)
    if (!addons::installBundledDue(from))
        return 0;
    // out of the APK into a folder of the app's own (the installer opens the package as a file of the file system)
    const QString dir = QDir::tempPath() + QStringLiteral("/qb-full-addons");
    QDir(dir).removeRecursively();
    if (!QDir().mkpath(dir))
        return -1;
    bool copied = true;
    for (const QFileInfo &fi : packages)
        copied = QFile::copy(fi.filePath(), dir + QLatin1Char('/') + fi.fileName()) && copied;
    QStringList log;
    QString error;
    const bool ok = copied && addons::installBundled(dir, &log, &error);
    for (const QString &l : log)
        qCInfo(lcStart, "full version: %s", qPrintable(l));
    if (!ok)
        qCWarning(lcStart, "full version: not every add-on could be installed: %s", qPrintable(copied ? error : QStringLiteral("a copy failed")));
    QDir(dir).removeRecursively();
    return ok ? int(packages.size()) : -1;
}

void tabletBeforeWindow()
{
    filesBeforeWindow();
    registerPen();
    spellingAtStart();
}

void startTablet(QMainWindow *window)
{
    if (!window)
        return;
    // The program comes as one APK (no program updates); add-ons come as packages since 0.91.3 (the writer, 2026-11-16:
    // signed add-ons allowed). (Android 0.109.0: Help's application menu command, hidden here before, is gone from the
    // program.)
    // Android puts the app away (Home, another app, the screen off) and may end it there without a word
    QObject::connect(qApp, &QGuiApplication::applicationStateChanged, window, [window](Qt::ApplicationState state) {
        static bool away = false;
        if (state == Qt::ApplicationActive) {
            away = false;
            return;
        }
        if (away)
            return;
        away = true;
        const bool saved = saveAllNow(window);
        qCInfo(lcStart, "tablet: put away by Android, the open project %s", saved ? "is saved" : "COULD NOT BE SAVED");
        // (Android 0.109.1, item 347) Android 17 allows an app that is not visible about half the memory of a visible one: the
        // models not in use go when the app is above that
        const QStringList gone = modelmem::ModelMemory::instance().onPutAway();
        if (!gone.isEmpty())
            qCInfo(lcStart, "tablet: put away above the memory Android allows an app it does not show: unloading %s", qPrintable(gone.join(QStringLiteral(", "))));
    });
    for (const QString &line : compile::PluginManager::instance().messages())
        qCInfo(lcStart, "tablet: plug-ins: %s", qPrintable(line));
    // 0.114.0: the engines and "Transcription Model" are parts of the app and come out of the APK (addons::bundledIds())
    {
        QStringList carried;
        for (const QString &id : addons::bundledIds())
            if (!addons::bundledPackage(id).isEmpty())
                carried << id;
        const QStringList missing = addons::bundledMissing();
        qCInfo(lcStart, "tablet: parts out of the app: %s; missing: %s", qPrintable(carried.isEmpty() ? QStringLiteral("none") : carried.join(QLatin1Char(' '))),
               qPrintable(missing.isEmpty() ? QStringLiteral("none") : missing.join(QLatin1Char(' '))));
    }
    // Android 0.94.0 (to-do item 79): the shortcuts by the keyboard's layout, read from the input method's language at
    // the first start (src/ui/KeyboardLayoutSystem.cpp); the start check shows what a tablet reports
    qCInfo(lcStart, "tablet: keyboard layout from the input method: %s (language %s); the shortcut set kept: %s",
           qPrintable(keyboardlayout::systemLayout().isEmpty() ? QStringLiteral("none") : keyboardlayout::systemLayout()),
           qPrintable(QGuiApplication::inputMethod() ? QGuiApplication::inputMethod()->locale().name() : QStringLiteral("?")),
           qPrintable(QSettings().value(QStringLiteral("keyboard/layoutSet")).toString()));
    // https needs OpenSSL's libraries out of the APK (File > Import > Web Page)
    qCInfo(lcStart, "tablet: secure connections (https) %s (%s)", QSslSocket::supportsSsl() ? "work" : "DO NOT WORK",
           qPrintable(QSslSocket::sslLibraryVersionString()));
    installOpener();
    filesAfterWindow(window);
    spellingAtStart(); // (again: on Android 9 and 10 the data folder can be written only once the access is given)
}

} // namespace mobile
} // namespace qb
