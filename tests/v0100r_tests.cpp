// 0.100.0, audit fixes of the official add-ons as parts of the program and of the dictionary downloads (findings BUILTIN-1 to
// BUILTIN-12). Each block names the finding it checks; the checks fail without the fix.
//   xvfb-run -a ./qb_v0100r_tests /tmp/shots
#include "core/Addons.h"
#include "core/Dictionaries.h"
#include "core/Launcher.h"
#include "core/Paths.h"
#include "ui/AddonDialogs.h"
#include "ui/AiDownloads.h"
#include "ui/DictionaryOffer.h"
#include "ui/Language.h"
#include "ui/OptionsDialog.h"
#include "ui/Theme.h"
#include "qbtest_host.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>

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
static bool makePackage(const QString &work, const QString &id, const QString &name, const QString &version, const QString &payloadPath,
                        const QByteArray &payload, const QString &out, const QString &secondPath = QString(), const QString &minApp = QStringLiteral("0.90.0"))
{
    const QString stage = work + QStringLiteral("/stage-") + id + QLatin1Char('-') + version;
    QDir(stage).removeRecursively();
    QJsonObject m{{QStringLiteral("id"), id}, {QStringLiteral("name"), name}, {QStringLiteral("version"), version},
                  {QStringLiteral("description"), QStringLiteral("A test package.")}, {QStringLiteral("author"), QStringLiteral("Test")},
                  {QStringLiteral("minApp"), minApp}};
    writeFile(stage + QStringLiteral("/manifest.json"), QJsonDocument(m).toJson());
    writeFile(stage + QStringLiteral("/payload/") + payloadPath, payload);
    if (!secondPath.isEmpty())
        writeFile(stage + QStringLiteral("/payload/") + secondPath, "SET UTF-8\n");
    qbtest::ToolProcess p;   // (Android: the tool on the test machine)
    p.start(QStringLiteral("python3"), {QStringLiteral("-I"), kSource + QStringLiteral("/tools/make-package.py"), QStringLiteral("addon"), stage, out});
    p.waitForFinished(60000);
    QDir(stage).removeRecursively();
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0 && QFileInfo::exists(out);
}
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
static QString installedVersion(const QString &id)
{
    for (const addons::Installed &i : addons::installedAddons())
        if (i.manifest.id == id)
            return i.manifest.version;
    return QString();
}
static bool isPartListed(const QString &id)
{
    for (const addons::Installed &i : addons::installedAddons())
        if (i.manifest.id == id)
            return i.builtIn;
    return false;
}
static void dropMarkers()
{
    for (const QString &f : QDir(dataDir()).entryList({QStringLiteral("builtin-*")}, QDir::Files))
        QFile::remove(dataDir() + QLatin1Char('/') + f);
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_DATA_DIR", (home.path() + QLatin1String("/appdata")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_NO_DIALOGS", "1");
    const QString work = home.path() + QStringLiteral("/work");
    QDir().mkpath(work);
    QLocale::setDefault(QLocale::c());
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100rTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100rTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    theme::apply();

    const QString v1 = work + QStringLiteral("/parts-v1"), v2 = work + QStringLiteral("/parts-v2");
    QDir().mkpath(v1);
    QDir().mkpath(v2);
    check(makePackage(work, QStringLiteral("tool-name-generator"), QStringLiteral("Name Generator"), QStringLiteral("1.0"), QStringLiteral("scripts/n.json"), "{\"v\":1}", v1 + QStringLiteral("/tool-name-generator.qbpkg"))
              && makePackage(work, QStringLiteral("themes-extra"), QStringLiteral("Extra Themes"), QStringLiteral("1.0"), QStringLiteral("themes/a.json"), "{\"v\":1}", v1 + QStringLiteral("/themes-extra.qbpkg"))
              && makePackage(work, QStringLiteral("tool-name-generator"), QStringLiteral("Name Generator"), QStringLiteral("2.0"), QStringLiteral("scripts/n.json"), "{\"v\":2}", v2 + QStringLiteral("/tool-name-generator.qbpkg"))
              && makePackage(work, QStringLiteral("themes-extra"), QStringLiteral("Extra Themes"), QStringLiteral("2.0"), QStringLiteral("themes/a.json"), "{\"v\":2}", v2 + QStringLiteral("/themes-extra.qbpkg")),
          QStringLiteral("test packages made"));
    QStringList log;
    QString err;

    // ---------------------------------------------------------------- BUILTIN-11 (and -1): the set of the running version
    std::printf("---- BUILTIN-11: going back to an older version, the set of the older version is installed\n");
    {
        check(addons::installBuiltin(v2, &log, &err) && installedVersion(QStringLiteral("tool-name-generator")) == QLatin1String("2.0"),
              QStringLiteral("the set of the newer version is installed"), err);
        // another program version starts (its marker is not there; the note of the installed set names the newer one)
        QFile::remove(dataDir() + QStringLiteral("/builtin-addons-installed-") + QStringLiteral(QB_APP_VERSION));
        QFile pf(dataDir() + QStringLiteral("/builtin-parts-for"));
        pf.open(QIODevice::WriteOnly | QIODevice::Truncate);
        pf.write("99.0\n");
        pf.close();
        // the pre-run of an AppImage (fill in): a newer part stays
        check(addons::installBuiltinFill(v1, &log, &err) && installedVersion(QStringLiteral("tool-name-generator")) == QLatin1String("2.0"),
              QStringLiteral("the pre-run of an AppImage does not undo the parts of a program update (fill in)"), err);
        // the older program itself: its own set, in the direction of the older version
        check(addons::installBuiltinDue(v1) && addons::installBuiltin(v1, &log, &err) && installedVersion(QStringLiteral("tool-name-generator")) == QLatin1String("1.0")
                  && installedVersion(QStringLiteral("themes-extra")) == QLatin1String("1.0"),
              QStringLiteral("the older program installs the parts that fit it, although newer ones are installed"), err);
        check(!addons::installBuiltinDue(v1), QStringLiteral("... and once that set is installed, nothing is due"));
        // an update after it: the set of the next version follows although the marker of the AppImage's folder is there
        QFile pf2(dataDir() + QStringLiteral("/builtin-parts-for"));
        pf2.open(QIODevice::WriteOnly | QIODevice::Truncate);
        pf2.write("0.0.1\n");
        pf2.close();
        check(addons::installBuiltinDue(v2) && addons::installBuiltin(v2, &log, &err) && installedVersion(QStringLiteral("tool-name-generator")) == QLatin1String("2.0"),
              QStringLiteral("BUILTIN-1: a folder with newer parts is installed although another folder was done before"), err);
        // a part for a newer program is not loaded by this one
        check(makePackage(work, QStringLiteral("themes-extra"), QStringLiteral("Extra Themes"), QStringLiteral("3.0"), QStringLiteral("themes/a.json"), "{}", work + QStringLiteral("/themes-new.qbpkg"), QString(), QStringLiteral("99.0.0")),
              QStringLiteral("a package that needs program 99.0.0 is made"));
        const int before = addons::contentDirs(QStringLiteral("themes")).size();
        // (written into the installed folder as the installer would: the manifest names minApp 99.0.0)
        const QString mf = addons::addonsRoot() + QStringLiteral("/themes-extra/manifest.json");
        QJsonObject mo = QJsonDocument::fromJson(readAll(mf)).object();
        mo.insert(QStringLiteral("minApp"), QStringLiteral("99.0.0"));
        writeFile(mf, QJsonDocument(mo).toJson());
        check(addons::contentDirs(QStringLiteral("themes")).size() == before - 1, QStringLiteral("an add-on made for a newer program is not loaded (minApp)"));
        mo.insert(QStringLiteral("minApp"), QStringLiteral("0.90.0"));
        writeFile(mf, QJsonDocument(mo).toJson());
    }

    // ---------------------------------------------------------------- BUILTIN-10: no foreign copy takes a part's place
    std::printf("---- BUILTIN-10: a package that is not the project's does not become a part\n");
    {
        const QString foreign = work + QStringLiteral("/foreign.qbpkg");
        makePackage(work, QStringLiteral("themes-extra"), QStringLiteral("Extra Themes"), QStringLiteral("9.0"), QStringLiteral("themes/a.json"), "{}", foreign);
        bool restart = false;
        QString why;
        qputenv("QB_REQUIRE_SIGNED", "1");   // test builds take unsigned packages otherwise
        check(!addons::install(foreign, &log, &why, &restart, addons::Unsigned::AllowAll) && why.contains(QLatin1String("part of the program")) && installedVersion(QStringLiteral("themes-extra")) == QLatin1String("2.0"),
              QStringLiteral("an unsigned package with a part's id is refused, also after the warning"), why);
        check(addons::inspect(foreign).note.contains(QLatin1String("part of the program")), QStringLiteral("the install window says that a part of the program is replaced"), addons::inspect(foreign).note);
        qunsetenv("QB_REQUIRE_SIGNED");
        // a copy that does not come from the program's folder (an old copy, a copy of a former release) is no part: it can be removed
        QFile::remove(addons::addonsRoot() + QStringLiteral("/themes-extra/.builtin-part"));
        check(!isPartListed(QStringLiteral("themes-extra")), QStringLiteral("an installed copy without the mark of the program's folder is not listed as a part"));
        QFile::remove(dataDir() + QStringLiteral("/builtin-addons-installed-") + QStringLiteral(QB_APP_VERSION));
        QFile::remove(dataDir() + QStringLiteral("/builtin-parts-for"));
        // ... a newer copy of that kind does not keep the real part out
        const QString mf = addons::addonsRoot() + QStringLiteral("/themes-extra/manifest.json");
        QJsonObject mo = QJsonDocument::fromJson(readAll(mf)).object();
        mo.insert(QStringLiteral("version"), QStringLiteral("9.0"));
        writeFile(mf, QJsonDocument(mo).toJson());
        check(addons::installBuiltin(v2, &log, &err) && installedVersion(QStringLiteral("themes-extra")) == QLatin1String("2.0") && isPartListed(QStringLiteral("themes-extra")),
              QStringLiteral("the program's part replaces a newer copy that is not its own, and is a part again"), err);
        QString rm;
        check(!addons::removeAddon(QStringLiteral("themes-extra"), &rm), QStringLiteral("a part cannot be removed"));
    }

    // ---------------------------------------------------------------- BUILTIN-3: only the parts, as packages of kind addon
    std::printf("---- BUILTIN-3: a folder of parts takes parts only\n");
    {
        const QString odd = work + QStringLiteral("/parts-odd");
        QDir().mkpath(odd);
        makePackage(work, QStringLiteral("my-extra"), QStringLiteral("My Extra"), QStringLiteral("1.0"), QStringLiteral("scripts/m.json"), "{}", odd + QStringLiteral("/my-extra.qbpkg"));
        makePackage(work, QStringLiteral("themes-extra"), QStringLiteral("Extra Themes"), QStringLiteral("5.0"), QStringLiteral("themes/a.json"), "{}", odd + QStringLiteral("/other-name.qbpkg"));
        dropMarkers();
        QString e;
        QStringList l;
        const bool ok = addons::installBuiltin(odd, &l, &e);
        check(!ok && installedVersion(QStringLiteral("my-extra")).isEmpty() && installedVersion(QStringLiteral("themes-extra")) == QLatin1String("2.0")
                  && e.contains(QLatin1String("not a part of the program")),
              QStringLiteral("a package that is no part (other id, or a name that is not its id) is not installed, and the failure is told"), e);
    }

    // ---------------------------------------------------------------- BUILTIN-4: damaged parts are found and repaired
    std::printf("---- BUILTIN-4: a damaged part is installed again\n");
    {
        dropMarkers();
        qputenv("QB_BUILTIN_ADDONS", v2.toUtf8());
        addons::installBuiltin(v2, &log, &err);
        const QString file = addons::addonsRoot() + QStringLiteral("/tool-name-generator/scripts/n.json");
        check(QFile::exists(file), QStringLiteral("the part's file is there"));
        writeFile(file, "cut");   // a damaged file with the manifest intact
        dropMarkers();
        log.clear();
        check(addons::installBuiltin(v2, &log, &err) && readAll(file) == QByteArray("{\"v\":2}"),
              QStringLiteral("a part with a damaged file is not \"there\": it is installed again (the sizes are checked)"), err + log.join(QLatin1Char('|')));
        writeFile(file, "cut");
        log.clear();
        check(addons::repairBuiltin(&log, &err) && readAll(file) == QByteArray("{\"v\":2}"), QStringLiteral("\"Repair Parts\" installs it again, whatever the marker says"), err);
        AddonManagerDialog dlg;
        auto *repair = dlg.findChild<QPushButton *>(QStringLiteral("repairParts"));
        check(repair && repair->isEnabled(), QStringLiteral("the Add-on Manager has the button Repair Parts"));
        // a part that cannot be installed: the failure is counted and told; after two failed starts it is not tried at every start
        const QString bad = work + QStringLiteral("/parts-bad");
        QDir().mkpath(bad);
        writeFile(bad + QStringLiteral("/import-web.qbpkg"), "not a package");
        dropMarkers();
        QString e1, e2;
        const bool a = addons::installBuiltin(bad, &log, &e1);
        const bool stillDue = addons::installBuiltinDue(bad);
        const bool b = addons::installBuiltin(bad, &log, &e2);
        check(!a && !b && !e1.isEmpty() && stillDue && !addons::installBuiltinDue(bad),
              QStringLiteral("a part that fails reports why; it is tried at the next start once, then the writer decides (Repair Parts)"), e1);
        dropMarkers();
        qunsetenv("QB_BUILTIN_ADDONS");
    }

    // ---------------------------------------------------------------- BUILTIN-12: the packed copies
    std::printf("---- BUILTIN-12: packed copies of the parts of old program versions\n");
    {
        const QString core = addons::coreRoot();
        for (const QString &v : {QStringLiteral("0.5.0"), QStringLiteral("0.5.1"), QStringLiteral(QB_APP_VERSION)}) {
            writeFile(core + QLatin1Char('/') + v + QStringLiteral("/builtin-addons/x.qbpkg"), "x");
            writeFile(core + QLatin1Char('/') + v + QStringLiteral("/manifest.json"), "{}");
        }
        QJsonObject st;
        st.insert(QStringLiteral("active"), QStringLiteral("0.5.1"));
        launcher::writeState(st);
        addons::pruneOldPartCopies();
        check(!QDir(core + QStringLiteral("/0.5.0/builtin-addons")).exists() && QDir(core + QStringLiteral("/0.5.1/builtin-addons")).exists()
                  && QDir(core + QLatin1Char('/') + QStringLiteral(QB_APP_VERSION) + QStringLiteral("/builtin-addons")).exists() && QFile::exists(core + QStringLiteral("/0.5.0/manifest.json")),
              QStringLiteral("the packed parts of versions that are neither running nor active nor the way back are removed; the versions stay"));
    }

    // ---------------------------------------------------------------- BUILTIN-8: the notice
    std::printf("---- BUILTIN-8: the notice after an update\n");
    {
        const QString n = addons::partsInstalledNotice({QStringLiteral("Import Web Page"), QStringLiteral("Media Playback")});
        check(n.contains(QLatin1String("Import Web Page, Media Playback")) && n.contains(QLatin1String("switched on")) && addons::partsInstalledNotice({}).isEmpty(),
              QStringLiteral("the notice names the parts that came back, switched on"), n);
        addons::addStartNotice(n);
        check(addons::takeStartNotice() == n && addons::takeStartNotice().isEmpty(), QStringLiteral("it is shown once, at the next window"));
    }

    // ---------------------------------------------------------------- BUILTIN-7 and BUILTIN-6: dictionaries
    std::printf("---- BUILTIN-7 and BUILTIN-6: dictionaries\n");
    {
        const QString dictSource = work + QStringLiteral("/release");
        QDir().mkpath(dictSource);
        makePackage(work, QStringLiteral("dictionary-fr"), QStringLiteral("French spelling dictionary"), QStringLiteral("1.0"), QStringLiteral("dictionaries/fr_FR.dic"),
                    "1\nbonjour\n", dictSource + QStringLiteral("/dictionary-fr.qbpkg"), QStringLiteral("dictionaries/fr_FR.aff"));
        const dictionaries::Entry &fr = *dictionaries::forSpell(QStringLiteral("fr_FR"));
        bool restart = false;
        addons::install(dictSource + QStringLiteral("/dictionary-fr.qbpkg"), &log, &err, &restart, addons::Unsigned::AllowAll);
        addons::setEnabled(fr.id, false);
        check(dictionaries::installed(fr.id) && dictionaries::switchedOff(fr.id), QStringLiteral("a switched-off dictionary is told apart from a missing one"));
        QSettings().setValue(QStringLiteral("editing/spellLanguage"), QStringLiteral("en_US"));
        OptionsDialog od(nullptr, OptionsDialog::Editing);
        od.show();
        auto *combo = od.findChild<QComboBox *>(QStringLiteral("optSpellLanguage"));
        const int at = combo ? combo->findData(QStringLiteral("fr_FR")) : -1;
        check(at >= 0 && combo->itemText(at).contains(QLatin1String("switched off")) && !combo->itemText(at).contains(QLatin1String("not downloaded")),
              QStringLiteral("Options > Editing says \"switched off\" and not \"not downloaded\""), at >= 0 ? combo->itemText(at) : QString());
        qunsetenv("QB_NO_DIALOGS");   // the question is shown (answered below)
        answerModal(QMessageBox::Yes);
        check(dictoffer::offer(nullptr, fr) && !dictionaries::switchedOff(fr.id), QStringLiteral("choosing it asks to switch it on, and does"));
        qputenv("QB_NO_DIALOGS", "1");
        addons::removeAddon(fr.id, &err);

        // BUILTIN-6: a local server answers with far more than the dictionary's size
        struct Server {
            QTcpServer s;
            qint64 bytes = 0;
            bool announce = true;
        } server;
        server.bytes = 4 * 1024 * 1024;
        server.s.listen(QHostAddress::LocalHost);
        QObject::connect(&server.s, &QTcpServer::newConnection, [&] {
            while (QTcpSocket *c = server.s.nextPendingConnection()) {
                QObject::connect(c, &QTcpSocket::readyRead, c, [&server, c] {
                    c->readAll();
                    const QByteArray body(int(server.bytes), 'x');
                    c->write("HTTP/1.1 200 OK\r\n" + (server.announce ? "Content-Length: " + QByteArray::number(body.size()) + "\r\n" : QByteArray()) + "Connection: close\r\n\r\n" + body);
                    c->disconnectFromHost();
                });
            }
        });
        qputenv("QB_AI_ENGINE_SOURCE", QStringLiteral("http://127.0.0.1:%1/").arg(server.s.serverPort()).toUtf8());
        for (const bool announce : {true, false}) {
            server.announce = announce;
            QString message;
            bool good = true;
            QEventLoop loop;
            AiDownloads &d = AiDownloads::instance();
            QMetaObject::Connection c = QObject::connect(&d, &AiDownloads::finished, &loop, [&](const QString &what, bool ok, const QString &text) {
                if (what != fr.id)
                    return;
                good = ok;
                message = text;
                loop.quit();
            });
            d.installEngine(fr.id);
            QTimer::singleShot(30000, &loop, &QEventLoop::quit);
            if (message.isEmpty() && good)
                loop.exec();
            QObject::disconnect(c);
            check(!good && message.contains(QLatin1String("larger than announced")) && !dictionaries::installed(fr.id),
                  QStringLiteral("a dictionary of 0.3 MB is not taken as a 4 MB answer (%1)").arg(announce ? QStringLiteral("announced size") : QStringLiteral("no size")), message);
        }
    }

    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
