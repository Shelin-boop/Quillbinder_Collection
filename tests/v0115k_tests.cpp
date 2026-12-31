// 0.115.0: "Remove From the List..." for the encrypted projects of this device (only the entry goes; the project, its backups and the access of this device
// stay, and opening the project brings it back), and the recovery sheet as a PDF without joined letters, whose words are accepted when they are copied
// out of an older one.
//
//   xvfb-run -a ./qb_v0115k_tests /tmp/shots       (QB_V0115K_PART=list|letters: one part)
// Exit code = number of failed checks.
static const char *kSuite = "v0115k";
#include "keys_window_fixture.h"
#include "core/crypto/Passphrase.h"
#include <QFontDatabase>
#include <QMessageBox>

static QTreeWidgetItem *entry(QTreeWidget *list, const QString &title)
{
    for (int i = 0; i < list->topLevelItemCount(); ++i)
        if (list->topLevelItem(i)->text(0).startsWith(title))
            return list->topLevelItem(i);
    return nullptr;
}

static void choose(QTreeWidget *list, const QString &title)
{
    list->clearSelection();
    if (QTreeWidgetItem *it = entry(list, title))
        it->setSelected(true);
    QTest::qWait(20);
}

static void list(const QString &W)
{
    std::printf("== Remove From the List...\n");
    const QStringList titles{QS("First Trip"), QS("Second Trip"), QS("Third Trip")};
    QStringList index, words;
    for (const QString &t : titles)
        index << make(W, t, QS("Written on the way. Secretword"));
    Window w;
    for (int i = 0; i < 3; ++i) {
        check(w.openProject(index[i]), QS("(%1 is open)").arg(titles[i]));
        words << encryptByHand(w, QS("encrypt%1").arg(i));
    }
    const QString folder = QFileInfo(index[1]).absolutePath(), set = settingsOf(folder).keySet;

    QStringList asked;
    bool yes = false;
    encui::hooks().confirm = [&](QWidget *, const QString &, const QString &text) {
        asked << text;
        return yes;
    };
    OptionsDialog od(&w, 0);
    od.resize(960, 760);
    od.showSection(OptionsDialog::SEncryption);
    od.show();
    QTest::qWait(150);
    auto *l = od.findChild<QTreeWidget *>(QS("encProjectList"));
    auto *off = od.findChild<QPushButton *>(QS("encOffList"));
    check(l && off && l->topLevelItemCount() == 3, QS("(three projects in the list, and the button)"));
    if (!l || !off)
        return;
    choose(l, titles[2]);
    check(!off->isEnabled() && !off->toolTip().isEmpty(), QS("The open project cannot be taken off, and the tool tip says why"), off->toolTip());
    choose(l, titles[1]);
    check(off->isEnabled(), QS("Another one can"));
    shot(&od, QS("list"));
    const QByteArray files = [&] {
        QByteArray all;
        QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        QStringList names;
        while (it.hasNext())
            names << it.next();
        names.sort();
        for (const QString &n : std::as_const(names)) {
            QFile f(n);
            if (f.open(QIODevice::ReadOnly))
                all += n.toUtf8() + f.readAll();
        }
        return all;
    }();
    const QString sheet = pk::keptOf(set).sheet;
    off->click();
    check(asked.size() == 1 && asked[0].contains(titles[1]) && asked[0].contains(sheet) && l->topLevelItemCount() == 3 && !pk::keptOf(set).offList,
          QS("The question names the project and the number of its sheet; No changes nothing"), asked.join(QLatin1Char('|')));
    std::printf("      \"%s\"\n", qPrintable(asked.value(0)));
    yes = true;
    off->click();
    check(l->topLevelItemCount() == 2 && !entry(l, titles[1]) && l->selectedItems().size() == 1, QS("Yes: the entry is gone, and the next one is chosen"));
    shot(&od, QS("one-less"));
    OptionsDialog again(&w, 0);
    again.showSection(OptionsDialog::SEncryption);
    check(again.findChild<QTreeWidget *>(QS("encProjectList"))->topLevelItemCount() == 2, QS("... also when the window is opened anew"));
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    QStringList names;
    while (it.hasNext())
        names << it.next();
    names.sort();
    QByteArray after;
    for (const QString &n : std::as_const(names)) {
        QFile f(n);
        if (f.open(QIODevice::ReadOnly))
            after += n.toUtf8() + f.readAll();
    }
    check(!after.isEmpty() && after == files, QS("No file of the project was touched"));
    check(pk::hasAccess(set) && pk::keptOf(set).sheet == sheet && pk::wordsOpen(pk::projectFileOf(folder), words[1]), QS("This device keeps its access, and the words are the same"));
    od.reject();
    // (a backup is opened with what this device keeps of all its projects)
    const QList<pk::Kept> kept = pk::kept();
    check(std::any_of(kept.begin(), kept.end(), [&](const pk::Kept &k) { return k.set == set; }) && pk::read(folder).here == pk::Right::Own,
          QS("... also for the project's backups, which are opened with it"));
    // opened again: back on the list
    w.closeProject();
    int wordsAsked = 0;
    sheetui::hooks().words = [&](const QString &) {
        ++wordsAsked;
        return QString();
    };
    check(w.openProject(folder + QS("/project.qbx")) && textOf(w.project()).contains(QLatin1String("Secretword")) && wordsAsked == 0, QS("The project opens as before, without the six words"));
    sheetui::hooks() = {};
    OptionsDialog back(&w, 0);
    back.showSection(OptionsDialog::SEncryption);
    auto *bl = back.findChild<QTreeWidget *>(QS("encProjectList"));
    check(bl->topLevelItemCount() == 3 && entry(bl, titles[1]) && entry(bl, titles[1])->text(1) == sheet, QS("... and it is back on the list, with its sheet"));
    // a project that somebody else owns, and one whose folder is gone
    choose(bl, titles[0]);
    w.closeProject();
    QDir(QFileInfo(index[0]).absolutePath()).removeRecursively();
    back.findChild<QPushButton *>(QS("encOffList"))->click();
    check(!entry(bl, titles[0]) && pk::keptOf(set).sheet == sheet, QS("A project whose folder is gone can be taken off, too"));
    encui::hooks() = {};
}

static void letters(const QString &W)
{
    std::printf("== the letters of the recovery sheet\n");
    // words of the program's list with every pair that a font may join
    QStringList with;
    for (const char *pair : {"ff", "fi", "fl", "ffi", "ft", "tt"})
        for (const QString &x : passphrase::words())
            if (x.contains(QLatin1String(pair)) && !with.contains(x)) {
                with << x;
                break;
            }
    while (with.size() < 6)
        with << QS("abacus");
    const QString words = with.mid(0, 6).join(QLatin1Char(' '));
    std::printf("      %s\n", qPrintable(words));
    const QString tool = QStandardPaths::findExecutable(QS("pdftotext"));
    const QFont program = QApplication::font();
    int tried = 0;
    for (const QString &family : {QS("DejaVu Sans"), QS("Carlito"), QS("Noto Sans"), QS("Liberation Sans")}) {
        if (tool.isEmpty() || !QFontDatabase::families().contains(family))
            continue;
        ++tried;
        QApplication::setFont(QFont(family, 10));
        sheetui::Sheet s;
        s.title = QS("My Novel");
        s.id = QS("K7T2M");
        s.number = QS("AB12-CD34");
        s.words = words;
        const QString pdf = W + QLatin1Char('/') + QString(family).remove(QLatin1Char(' ')) + QS(".pdf");
        QPrinter p(QPrinter::HighResolution);
        p.setOutputFormat(QPrinter::PdfFormat);
        p.setOutputFileName(pdf);
        const bool printed = sheetui::print(&p, s);
        QProcess t;
        t.start(tool, {QS("-enc"), QS("UTF-8"), QS("-layout"), pdf, QS("-")});
        t.waitForFinished();
        const QString text = QString::fromUtf8(t.readAllStandardOutput()); // (as it is: no sign is taken apart here)
        QStringList missing;
        for (const QString &x : words.split(QLatin1Char(' ')))
            if (!text.contains(x))
                missing << x;
        check(printed && missing.isEmpty() && text.contains(s.number), QS("%1: every word can be copied out of the PDF letter by letter").arg(family), missing.join(QS(", ")) + QLatin1Char('\n') + text.left(900));
    }
    QApplication::setFont(program);
    check(tried > 1, QS("(fonts that join letters were tried)"), QString::number(tried));
    // words copied out of a sheet that an earlier version made: one sign for two letters, and signs that nobody sees
    const QString joined = QString(words).replace(QLatin1String("ffi"), QString(QChar(0xFB03))).replace(QLatin1String("ff"), QString(QChar(0xFB00)))
                               .replace(QLatin1String("fi"), QString(QChar(0xFB01))).replace(QLatin1String("fl"), QString(QChar(0xFB02)));
    QStringList unknown;
    check(joined != words && pk::normalWords(joined, &unknown) == words && unknown.isEmpty(), QS("Words with joined signs are accepted"), pk::normalWords(joined) + QS(" / ") + unknown.join(QLatin1Char(',')));
    check(pk::normalWords(QS(" ") + with[0].toUpper() + QChar(0x00A0) + with[1].left(2) + QChar(0x200B) + with[1].mid(2) + QS("\n") + with[2]) == with.mid(0, 3).join(QLatin1Char(' ')),
          QS("... with capitals, a fixed space, and a sign without a width, too"));
    check(pk::normalWords(QS("abacus hosre"), &unknown) == QLatin1String("abacus hosre") && unknown == QStringList{QS("hosre")}, QS("... and a typing error stays one"));
    // the whole way: a project whose words are given in that form
    const QString index = make(W, QS("Coffee"), QS("Secretword"));
    Window w;
    check(w.openProject(index), QS("(a project is open)"));
    const QString own = encryptByHand(w, QS("letters"));
    const QString folder = QFileInfo(index).absolutePath();
    QString wide; // (whatever the words are: each letter in its wide form, which looks the same and is another sign)
    for (const QChar c : own)
        wide += c == QLatin1Char(' ') ? c : QChar(c.unicode() - 0x21 + 0xFF01);
    check(pk::wordsOpen(pk::projectFileOf(folder), wide), QS("The words open the project's recovery key in that form"));
}

int main(int argc, char **argv)
{
    QTemporaryDir own;
    const QString home = qEnvironmentVariable("QB_V0115K_HOME", own.path());
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + QS("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home + QS("/data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home + QS("/run")).toUtf8());
    QDir().mkpath(home + QS("/run"));
    QFile::setPermissions(home + QS("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_TEST_KEYSTORE", (QS("file:") + home + QS("/store")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    QCoreApplication::setOrganizationName(QS("QuillbinderV0115kTest"));
    QCoreApplication::setApplicationName(QS("QuillbinderV0115kTest"));
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs); // (the Windows line: its own file window cannot be driven by a test)
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QS("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.backupOnClose = as.backupOnOpen = as.backupOnManualSave = false;
    if (!available()) {
        check(false, QS("this build has the encryption (tools/get-crypto.sh before configure)"));
        return failures;
    }
    pk::setOwnCard(QS("dev-pc"), QS("Workstation"), {});
    const QString only = qEnvironmentVariable("QB_V0115K_PART");
    const struct { const char *name; void (*run)(const QString &); } parts[] = {{"list", list}, {"letters", letters}};
    for (const auto &p : parts)
        if (only.isEmpty() || only == QLatin1String(p.name)) {
            QTemporaryDir w;
            p.run(w.path());
            for (const pk::Kept &k : pk::kept())
                pk::forget(k.set);
        }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
