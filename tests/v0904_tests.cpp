// 0.90.4 beta (2026-11-13): the requirements drawn from Linux 0.90.3 that also hold for Linux (the Windows parts are in the
// Windows line since 0.108.0):
//  - W-06: saved web pages in older character sets (windows-1252 with its curved quotes, dash and euro sign,
//    ISO 8859-15, an unknown name) read without ICU;
//  - W-12: the download page and the release text.
// Saves screenshots into the folder given as first argument. Exit code = number of failed checks.
//
//   xvfb-run -a ./qb_v0904_tests /tmp/shots
#include "AppInfo.h"
#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/Platform.h"
#include "core/Project.h"
#include "core/WebArchive.h"
#include "import/FileImporter.h"
#include "import/ImporterApi.h"
#include "ui/AppSettings.h"
#include "ui/WinKeys.h"
#include "ui/LinkOpen.h"
#include "ui/MediaView.h"

#include <QApplication>
#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontInfo>
#include <QImage>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QShortcut>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QVBoxLayout>
#include <cstdio>
#include <memory>


using namespace qb;

static int failures = 0;
static QString outDir;

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(3000)));
    }
    std::fflush(stdout);
}

[[maybe_unused]] static void note(const QString &text)
{
    std::printf("      (%s)\n", qPrintable(text));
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

static void writeAll(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(data);
}

static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static QByteArray pngBytes(const QColor &c)
{
    QImage img(24, 16, QImage::Format_RGB32);
    img.fill(c);
    QByteArray bytes;
    QBuffer b(&bytes);
    b.open(QIODevice::WriteOnly);
    img.save(&b, "PNG");
    return bytes;
}

// ------------------------------------------------------------------------------------------------------------------
// W-06: pages in older character sets

static QByteArray archiveWith(const QByteArray &charset, const QByteArray &body)
{
    QByteArray a;
    a += "From: <Saved by a browser>\r\nSubject: Old page\r\nMIME-Version: 1.0\r\n";
    a += "Content-Type: multipart/related; type=\"text/html\"; boundary=\"----=_Part_7\"\r\n\r\n";
    a += "------=_Part_7\r\nContent-Type: text/html; charset=\"" + charset + "\"\r\n";
    a += "Content-Transfer-Encoding: 8bit\r\nContent-Location: https://example.org/old/page.html\r\n\r\n";
    a += body + "\r\n------=_Part_7--\r\n";
    return a;
}

static void characterSets(const QString &W)
{
    const QString L = QStringLiteral("character sets of saved pages: ");
    struct Case {
        const char *charset;
        QByteArray bytes;
        QString expected;
        const char *what;
    };
    const Case cases[] = {
        {"windows-1252", QByteArray("\x93" "Tide\x94 \x97 5\xA0\x80, caf\xE9"), QStringLiteral("\u201CTide\u201D \u2014 5\u00A0\u20AC, caf\u00E9"),
         "windows-1252: curved quotes, the dash, the euro sign"},
        {"iso-8859-15", QByteArray("5 \xA4, c\xBD" "ur"), QStringLiteral("5 \u20AC, c\u0153ur"), "ISO 8859-15: the euro sign and the oe ligature"},
        {"iso-8859-1", QByteArray("na\xEFve caf\xE9"), QStringLiteral("na\u00EFve caf\u00E9"), "ISO 8859-1"},
        {"utf-8", QByteArray("\xE2\x80\x9CTide\xE2\x80\x9D"), QStringLiteral("\u201CTide\u201D"), "UTF-8"},
    };
    int n = 0;
    for (const Case &c : cases) {
        const QByteArray mht = archiveWith(c.charset, "<html><head><meta charset=\"" + QByteArray(c.charset) + "\"></head><body><p>" + c.bytes + "</p></body></html>");
        QString page, err;
        const QString out = W + QStringLiteral("/charset-%1").arg(++n);
        const bool ok = webarchive::unpack(mht, out, &page, nullptr, &err);
        const QString html = QString::fromUtf8(readAll(page));
        check(ok && html.contains(c.expected), L + QString::fromLatin1(c.what), err + QLatin1String(" / ") + html.left(300));
    }
    // a name nobody knows: the page is still unpacked (its plain letters readable), nothing breaks
    const QByteArray mht = archiveWith("x-nobody-knows-9", "<html><body><p>Plain harbor words</p></body></html>");
    QString page, err;
    check(webarchive::unpack(mht, W + QLatin1String("/charset-unknown"), &page, nullptr, &err) && readAll(page).contains("Plain harbor words"),
          L + QStringLiteral("an unknown character set: the page is still unpacked"), err);
}

// ------------------------------------------------------------------------------------------------------------------
// W-12: the download page and the release text with the setup programs

static bool runPython(const QStringList &args, QString *output, const QString &inDir = QString())
{
    QProcess pr;
    pr.setProcessChannelMode(QProcess::MergedChannels);
    if (!inDir.isEmpty())
        pr.setWorkingDirectory(inDir);
    pr.start(QStringLiteral("python3"), args); // (also on the Windows runner, as v0650 and v0700 start it)
    const bool ok = pr.waitForFinished(60000) && pr.exitStatus() == QProcess::NormalExit && pr.exitCode() == 0;
    *output = QString::fromUtf8(pr.readAll());
    return ok;
}

static void downloadTexts(const QString &W)
{
    const QString L = QStringLiteral("downloads: ");
    const QString src = QStringLiteral(QB_TEST_SOURCE_DIR "/..");
    const QString dist = W + QLatin1String("/dist");
    const QStringList files = {QStringLiteral("Quillbinder-0.90.4-beta-x86_64.AppImage"),        QStringLiteral("Quillbinder-0.90.4-full-beta-x86_64.AppImage"),
                               QStringLiteral("quillbinder-0.90.4-update.qbpkg"),                 QStringLiteral("Quillbinder-0.90.4-windows-x64.zip"),
                               QStringLiteral("Quillbinder-0.90.4-full-windows-x64.zip"),         QStringLiteral("Quillbinder-0.90.4-windows-x64-setup.exe"),
                               QStringLiteral("Quillbinder-0.90.4-full-windows-x64-setup.exe"),   QStringLiteral("quillbinder-0.90.4-windows-update.qbpkg"),
                               QStringLiteral("Quillbinder-0.90.4-windows-x64-symbols.zip")};
    for (const QString &f : files)
        writeAll(dist + QLatin1Char('/') + f, "x");
    // the download page: tools/download-page.py <folder with the release's files> <tag> <folder for the page>
    auto cardOf = [&](const QString &names, const QString &site, QString *out) {
        runPython({QStringLiteral("-I"), src + QLatin1String("/tools/download-page.py"), names, QStringLiteral("v0.90.4-beta"), site}, out, src);
        const QString page = QString::fromUtf8(readAll(site + QLatin1String("/index.html")));
        const int at = page.indexOf(QLatin1String("data-system=\"windows\""));
        return at < 0 ? QString() : page.mid(at, page.indexOf(QLatin1String("</section>"), at) - at);
    };
    QString out;
    const QString card = cardOf(dist, W + QLatin1String("/site"), &out);
    check(!card.isEmpty(), L + QStringLiteral("(tools/download-page.py writes the page)"), out.left(800));
    if (!card.isEmpty()) {
        const int button = card.indexOf(QLatin1String("class=\"button\""));
        const QString buttonHtml = button < 0 ? QString() : card.mid(button, card.indexOf(QLatin1String("</a>"), button) - button);
        check(buttonHtml.contains(QLatin1String("/Quillbinder-0.90.4-full-windows-x64-setup.exe")),
              L + QStringLiteral("the Windows button downloads the full version's setup program"), buttonHtml);
        check(card.contains(QLatin1String("needs no admin rights")) && card.contains(QLatin1String("Choose a folder of your own"))
                  && !card.contains(QLatin1String("Unpack the zip file completely")),
              L + QStringLiteral("its steps describe the setup program: a folder of one's own, no admin rights"), card.left(1500));
        // Android 0.94.0 (to-do item 105): the card has the program alone (setup) and the update; the zip files are on
        // the add-ons page (the site's folder addons/)
        const QString addons = QString::fromUtf8(readAll(W + QLatin1String("/site/addons/index.html")));
        const int wat = addons.indexOf(QLatin1String("data-system=\"windows\""));
        const QString wAddons = wat < 0 ? QString() : addons.mid(wat, addons.indexOf(QLatin1String("</section>"), wat) - wat);
        check(card.contains(QLatin1String("/Quillbinder-0.90.4-windows-x64-setup.exe")) && card.contains(QLatin1String("/quillbinder-0.90.4-windows-update.qbpkg"))
                  && !card.contains(QLatin1String(".zip")) && !card.contains(QLatin1String("symbols")) && card.contains(QLatin1String("href=\"addons/#windows\""))
                  && wAddons.contains(QLatin1String("/Quillbinder-0.90.4-full-windows-x64.zip")) && wAddons.contains(QLatin1String("/Quillbinder-0.90.4-windows-x64.zip"))
                  && !wAddons.contains(QLatin1String("symbols")),
              L + QStringLiteral("the other Windows downloads: the program alone (setup) and the update on the card, the zip files on the add-ons page"),
              card.mid(card.indexOf(QLatin1String("Other downloads"))).left(1000) + QLatin1String(" | ") + wAddons.left(800));
    }
    // without setup programs the page is as before: the zip on the button, its steps about unpacking
    const QString dist2 = W + QLatin1String("/dist-zip-only");
    for (const QString &f : files)
        if (!f.endsWith(QLatin1String("-setup.exe")))
            writeAll(dist2 + QLatin1Char('/') + f, "x");
    const QString card2 = cardOf(dist2, W + QLatin1String("/site-zip-only"), &out);
    check(card2.contains(QLatin1String("Unpack the zip file completely")) && card2.contains(QLatin1String("/Quillbinder-0.90.4-full-windows-x64.zip"))
              && !card2.contains(QLatin1String("The full version as a zip file")) && !card2.contains(QLatin1String("setup")),
          L + QStringLiteral("a release without setup programs: the zip on the button, as before"), out.left(300) + card2.left(1200));
    // the release text (tools/release-notes.py <folder> --test): how to use the setup programs, and their rows
    QString notes;
    const bool wrote = runPython({QStringLiteral("-I"), src + QLatin1String("/tools/release-notes.py"), dist, QStringLiteral("--test")}, &notes, src);
    check(wrote && notes.contains(QLatin1String("Quillbinder-0.90.4-full-windows-x64-setup.exe")) && notes.contains(QLatin1String("needs no admin rights"))
              && notes.contains(QLatin1String("| Quillbinder-0.90.4-windows-x64-setup.exe |")) && notes.contains(QLatin1String("The zip files hold the same folders")),
          L + QStringLiteral("the release text explains the setup programs and lists them"), notes.left(2500));
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QLatin1String("/cache")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + QLatin1String("/run")).toUtf8());
    QDir().mkpath(home.path() + QLatin1String("/run"));
    QFile::setPermissions(home.path() + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("Quillbinder"));
    QCoreApplication::setApplicationName(QStringLiteral("Quillbinder"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    check(Project::compareVersionText(QLatin1String(QB_APP_VERSION), QStringLiteral("0.90.4")) >= 0, QStringLiteral("version 0.90.4 or newer"),
          QStringLiteral(QB_APP_VERSION_SHOWN));
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    AppSettings::instance().load();
    QTemporaryDir work;
    const QString W = QDir::cleanPath(work.path());

    characterSets(W);
    downloadTexts(W);

    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
