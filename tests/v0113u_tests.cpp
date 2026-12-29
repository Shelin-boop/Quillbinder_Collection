// 0.113.0, the window's part of a key for every project: Encrypted project with its recovery sheet (shown, printed, two words typed back; turned
// away from: nothing happens), File > Options > Encryption with the list of the encrypted projects, Test the Words..., New Recovery Words..., the
// list of devices (May let in others, Remove...), Save As with a key of its own, encrypted backups of a project in Scrivener format, and on another
// device (a run of this program of its own) the words for a project and for a backup.
//
//   xvfb-run -a ./qb_v0113u_tests /tmp/shots       (QB_V0113U_PART=encrypt|words|devices|copies|other: one part)
// Exit code = number of failed checks.
#include "core/Backup.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/ProjectSwitches.h"
#include "core/crypto/Vault.h"
#include "import/ScrivenerFormat.h"
#include "ui/AppSettings.h"
#include "ui/EncryptionPage.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"
#include "ui/ProjectAccess.h"
#include "ui/ProjectCryptoUi.h"
#include "ui/RecoverySheet.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPrinter>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QTimer>
#include <QTreeWidget>

#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;
using namespace qb::crypto;
namespace pk = qb::crypto::projectkeys;

static int failures = 0;
static QString outDir;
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
#define QS QStringLiteral

static void shot(QWidget *w, const QString &name) { w->grab().save(outDir + QS("/v0113u-") + name + QS(".png")); }

static bool until(const std::function<bool()> &f, int ms = 20000)
{
    QElapsedTimer t;
    t.start();
    while (!f() && t.elapsed() < ms)
        QTest::qWait(25);
    return f();
}

// does `f` with the next modal window of this name, once it is there
static void next(const QString &name, const std::function<void(QWidget *)> &f)
{
    auto tries = std::make_shared<int>(0);
    auto run = std::make_shared<std::function<void()>>();
    *run = [name, f, tries, run] {
        QWidget *w = QApplication::activeModalWidget();
        if (w && w->objectName() == name && w->isVisible()) {
            f(w);
            return;
        }
        if (++*tries < 600)
            QTimer::singleShot(30, *run);
        else
            check(false, QS("the window \"%1\" comes").arg(name), w ? w->objectName() : QS("none"));
    };
    QTimer::singleShot(30, *run);
}

static QStringList plainFiles(const QString &folder)
{
    QStringList l;
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next(), rel = QDir(folder).relativeFilePath(path);
        QFile f(path);
        if (!vault::isPlainName(rel) && !rel.startsWith(QLatin1String("settings/lock")) && f.open(QIODevice::ReadOnly) && !looksEncrypted(f.read(64)))
            l << rel;
    }
    return l;
}

static QString make(const QString &under, const QString &title, const QString &text)
{
    QDir().mkpath(under);
    QString err;
    auto p = Project::create(under, title, &err);
    if (!p)
        return QString();
    BinderItem *t = p->model()->createItem(p->draft(), -1, ItemType::Text, QS("Chapter One"));
    QTextCursor(p->docs()->text(t->id)).insertText(text);
    p->save(&err);
    return p->indexPath();
}

static QString textOf(Project *p)
{
    BinderItem *t = p && !p->draft()->children.isEmpty() ? p->draft()->children.last() : nullptr;
    return t ? p->docs()->text(t->id)->toPlainText() : QString();
}

static QStringList wordsShown(QWidget *sheet)
{
    QStringList l;
    for (int i = 1; i <= 6; ++i)
        if (auto *w = sheet->findChild<QLabel *>(QS("sheetWord%1").arg(i)))
            l << w->text();
    return l;
}

// the sheet's window as a writer uses it: reads the words, goes on, types the two that are asked for
static QString finishSheet(QWidget *w, const QString &name = QString(), bool wrongFirst = false)
{
    const QStringList words = wordsShown(w);
    if (!name.isEmpty())
        shot(w, name + QS("-sheet"));
    w->findChild<QPushButton *>(QS("sheetNext"))->click();
    auto *a = w->findChild<QLineEdit *>(QS("sheetAskA")), *b = w->findChild<QLineEdit *>(QS("sheetAskB"));
    const auto asked = [&](const char *label) {
        const QString t = w->findChild<QLabel *>(QLatin1String(label))->text();
        return words.value(QString(t).remove(QRegularExpression(QS("[^0-9]"))).toInt() - 1);
    };
    QPushButton *done = w->findChild<QPushButton *>(QS("sheetDone"));
    if (wrongFirst) {
        a->setText(asked("sheetAskALabel"));
        b->setText(QS("somethingelse"));
        done->click();
        check(w->isVisible() && !w->findChild<QLabel *>(QS("sheetWrong"))->text().isEmpty(), QS("a wrong word: the window says so and stays"));
        shot(w, name + QS("-check"));
    }
    a->setText(asked("sheetAskALabel"));
    b->setText(QS(" ") + asked("sheetAskBLabel").toUpper());
    done->click();
    return words.join(QLatin1Char(' '));
}

struct Window : MainWindow {
    Window()
    {
        resize(1100, 760);
        show();
        QTest::qWait(50);
    }
    ~Window() override { closeProject(); }
};

// File > Options > Encryption, ticked and left with OK; the sheet is finished on the way. The words.
static QString encryptByHand(Window &w, const QString &name)
{
    QString words;
    OptionsDialog od(&w, 0);
    od.resize(960, 760);
    od.showSection(OptionsDialog::SEncryption);
    od.show();
    QTest::qWait(100);
    od.findChild<QCheckBox *>(QS("encProject"))->setChecked(true);
    next(QS("recoverySheet"), [&](QWidget *s) { words = finishSheet(s, name, !name.isEmpty()); });
    od.accept();
    until([&] { return w.project() && w.project()->isEncrypted() && !QApplication::activeModalWidget(); });
    return words;
}

static void encrypt(const QString &W)
{
    std::printf("== Encrypted project: the sheet, two words typed back, and the files\n");
    const QString index = make(W, QS("My Novel"), QS("The first book. Secretword"));
    const QString folder = QFileInfo(index).absolutePath();
    Window w;
    check(w.openProject(index), QS("(a project is open)"));
    OptionsDialog od(&w, 0);
    od.resize(960, 760);
    od.showSection(OptionsDialog::SEncryption);
    od.show();
    QTest::qWait(150);
    auto *box = od.findChild<QCheckBox *>(QS("encProject"));
    auto *list = od.findChild<QTreeWidget *>(QS("encProjectList"));
    check(box && box->isEnabled() && !box->isChecked() && list && list->topLevelItemCount() == 0, QS("nothing has to be set up before: no key wizard"));
    shot(&od, QS("options-before"));
    // turned away from the sheet
    box->setChecked(true);
    next(QS("recoverySheet"), [](QWidget *s) {
        s->findChild<QPushButton *>(QS("sheetCancel"))->click();
    });
    QStringList errors;
    check(!od.findChild<EncryptionPage *>()->apply(&errors) && errors.size() == 1 && !box->isChecked(), QS("turned away from the sheet: the switch goes back, and the program says so"),
          errors.join(QLatin1Char('|')));
    std::printf("      \"%s\"\n", qPrintable(errors.value(0)));
    check(!QFile::exists(folder + QS("/encryption.json")) && !QFile::exists(folder + QS("/keys")) && pk::kept().isEmpty(), QS("... nothing was written, and no key is left behind"));
    od.reject();
    // and now all of it, printed as well
    const QString pdf = W + QS("/sheet.pdf");
    int printed = 0;
    sheetui::hooks().choosePrinter = [&](QPrinter *p) {
        ++printed;
        p->setOutputFormat(QPrinter::PdfFormat);
        p->setOutputFileName(pdf);
        return true;
    };
    next(QS("recoverySheet"), [](QWidget *s) { s->findChild<QPushButton *>(QS("sheetPrint"))->click(); });
    const QString words = encryptByHand(w, QS("encrypt"));
    sheetui::hooks() = {};
    check(words.split(QLatin1Char(' ')).size() == 6, QS("six words were shown"), words);
    check(w.project() && w.project()->isEncrypted() && textOf(w.project()).contains(QLatin1String("Secretword")), QS("the project is encrypted and open again"));
    const ProjectSettings s = settingsOf(folder);
    const pk::Info i = pk::read(folder);
    check(plainFiles(folder).isEmpty() && !s.keySet.isEmpty() && i.ok && i.here == pk::Right::Own && i.id == backup::projectId(w.project()), QS("with a key of its own, and every file encrypted to it"),
          plainFiles(folder).join(QS(", ")) + QS(" / ") + i.why + QS(" / ") + i.id);
    check(pk::wordsOpen(pk::projectFileOf(folder), words), QS("the words on the sheet are the right ones"));
    QByteArray all;
    for (const QString &dir : {W, QStandardPaths::writableLocation(QStandardPaths::AppDataLocation), QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)}) {
        QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QFile f(it.next());
            if (!f.fileName().endsWith(QLatin1String(".pdf")) && f.open(QIODevice::ReadOnly))
                all += f.readAll();
        }
    }
    check(!all.contains(words.toUtf8()), QS("the words are in no file of the program or the project"));
    check(printed == 1 && QFileInfo(pdf).size() > 2000, QS("the sheet was printed"));
    if (const QString tool = QStandardPaths::findExecutable(QS("pdftoppm")); !tool.isEmpty()) {
        QProcess::execute(tool, {QS("-r"), QS("70"), QS("-png"), pdf, outDir + QS("/v0113u-printed")});
        QProcess p;
        p.start(QStandardPaths::findExecutable(QS("pdftotext")), {QS("-layout"), pdf, QS("-")});
        p.waitForFinished();
        // (the program's font writes the line in a number with a sign of its own)
        const QString text = QString::fromUtf8(p.readAllStandardOutput()).replace(QRegularExpression(QS("[\\x{E000}-\\x{F8FF}]")), QS("-"));
        bool there = text.contains(i.sheet) && text.contains(QLatin1String("My Novel")) && text.contains(QLatin1Char('#') + i.id) && text.count(QLatin1Char('\f')) == 2;
        for (const QString &x : words.split(QLatin1Char(' ')))
            there = there && text.contains(x);
        check(there, QS("two sides, with the title, the numbers, and the words"), text);
    }
    // the list
    OptionsDialog od2(&w, 0);
    od2.resize(960, 760);
    od2.showSection(OptionsDialog::SEncryption);
    od2.show();
    QTest::qWait(150);
    list = od2.findChild<QTreeWidget *>(QS("encProjectList"));
    const QTreeWidgetItem *it = list->topLevelItem(0);
    check(list->topLevelItemCount() == 1 && it->text(0).contains(QLatin1String("My Novel")) && it->text(1) == i.sheet && it->text(2) == QDate::currentDate().toString(Qt::ISODate),
          QS("File > Options > Encryption lists the project with its sheet"), it ? it->text(0) + QLatin1Char('|') + it->text(1) + QLatin1Char('|') + it->text(2) : QString());
    check(od2.findChild<QTreeWidget *>(QS("encKeyList"))->topLevelItemCount() == 0, QS("the program's own keys are not among the writer's keys"));
    shot(&od2, QS("options-after"));
    // off, and on again with the same sheet
    od2.findChild<QCheckBox *>(QS("encProject"))->setChecked(false);
    od2.accept();
    check(until([&] { return w.project() && !w.project()->isEncrypted(); }) && textOf(w.project()).contains(QLatin1String("Secretword")), QS("turned off: the files are plain again"));
    check(settingsOf(folder).encryptedBackups && settingsOf(folder).keySet == s.keySet, QS("... its backups stay encrypted, with the project's key"));
    QString why;
    check(projectSwitches().setProjectEncrypted(true, &why) && until([&] { return w.project() && w.project()->isEncrypted(); }) && settingsOf(folder).recipients == s.recipients,
          QS("... and turned on again it is the same key and the same sheet, without a question"), why);
}

static void words(const QString &W)
{
    std::printf("== Test the Words..., New Recovery Words...\n");
    const QString index = make(W, QS("My Novel"), QS("The first book. Secretword"));
    const QString folder = QFileInfo(index).absolutePath();
    Window w;
    w.openProject(index);
    const QString old = encryptByHand(w, QString());
    const QString oldSheet = pk::read(folder).sheet;
    QStringList said;
    encui::hooks().notify = [&](QWidget *, const QString &, const QString &text, bool) { said << text; };
    {
        OptionsDialog od(&w, 0);
        od.resize(960, 760);
        od.showSection(OptionsDialog::SEncryption);
        od.show();
        QTest::qWait(100);
        auto *list = od.findChild<QTreeWidget *>(QS("encProjectList"));
        const QByteArray before = pk::projectFileOf(folder);
        next(QS("recoveryWords"), [&](QWidget *d) {
            auto *edit = d->findChild<QPlainTextEdit *>(QS("wordsEdit"));
            auto *said = d->findChild<QLabel *>(QS("wordsSaid"));
            auto *go = d->findChild<QPushButton *>(QS("wordsGo"));
            QTest::keyClicks(edit, QS("abacus hosre "));
            check(!go->isEnabled() && said->text().contains(QLatin1String("hosre")) && !said->text().contains(QLatin1String("abacus")), QS("a typing error is named while the words are typed"), said->text());
            shot(d, QS("words-typing"));
            edit->setPlainText(QS("abacus abdomen abdominal abide abiding ability"));
            check(go->isEnabled(), QS("(six words)"));
            go->click();
            check(d->isVisible() && said->text().contains(oldSheet), QS("the words of another sheet: the window says so, with the number of the right one"), said->text());
            shot(d, QS("words-wrong"));
            edit->setPlainText(QString(old).replace(QLatin1Char(' '), QS("\n")));
            go->click();
        });
        od.findChild<QPushButton *>(QS("encTest"))->click();
        check(said.size() == 1 && said.first().contains(oldSheet), QS("the right words: the program says so"), said.join(QLatin1Char('|')));
        check(list->topLevelItem(0)->text(3) == QDate::currentDate().toString(Qt::ISODate) && pk::projectFileOf(folder) == before, QS("... the list has the day, and the project was not touched"),
              list->topLevelItem(0)->text(3));
        shot(&od, QS("options-tested"));
        // new words: the window closes, and the sheet comes
        QString fresh;
        next(QS("recoverySheet"), [&](QWidget *s) {
            check(wordsShown(s).join(QLatin1Char(' ')) != old, QS("New Recovery Words...: other words"));
            shot(s, QS("new-words"));
            s->findChild<QPushButton *>(QS("sheetCancel"))->click();
        });
        qputenv("QB_NO_DIALOGS", "1");
        od.findChild<QPushButton *>(QS("encNewWords"))->click();
        check(!od.isVisible(), QS("File > Options is closed for it"));
        QTest::qWait(1500);
        check(until([&] { return !QApplication::activeModalWidget(); }) && pk::read(folder).sheet == oldSheet && settingsOf(folder).recipients.recovery == pk::read(folder).recovery
                  && w.project() && w.project()->isEncrypted(),
              QS("turned away from the new sheet: the old one stays the right one"));
        const QByteArray sealed = [&] { QFile f(w.project()->indexPath()); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }();
        next(QS("recoverySheet"), [&](QWidget *s) { fresh = finishSheet(s); });
        projectSwitches().newWords();
        check(until([&] { return pk::read(folder).sheet != oldSheet && w.project() && !QApplication::activeModalWidget(); }), QS("the project has the new sheet"));
        QTest::qWait(300);
        qunsetenv("QB_NO_DIALOGS");
        const QByteArray file = pk::projectFileOf(folder);
        check(pk::wordsOpen(file, fresh) && !pk::wordsOpen(file, old), QS("the new words open it, the old ones do not"));
        check(textOf(w.project()).contains(QLatin1String("Secretword")) && settingsOf(folder).converting.isEmpty() && plainFiles(folder).isEmpty(), QS("... and every file was encrypted once more"));
        QFile f(w.project()->indexPath());
        check(f.open(QIODevice::ReadOnly) && f.readAll() != sealed && pk::keptOf(settingsOf(folder).keySet).tested.isEmpty() && !pk::keptOf(settingsOf(folder).keySet).confirmed.isEmpty(),
              QS("the list knows the new sheet: made now, not tested yet"));
    }
    encui::hooks() = {};
}

static ServerKey strangersCard(const QString &device, const QString &name)
{
    KeyRing ring;
    Error e = Error::None;
    const QString f = ring.createProgramKey(QS("Quillbinder device key"), "x", KeyRing::Passphrase::Random, &e);
    return {device, name, f, ring.exportPublicKey(f), QByteArray("proof"), false};
}

static void devices(const QString &W)
{
    std::printf("== the list of devices\n");
    const QString index = make(W, QS("My Novel"), QS("The first book. Secretword"));
    const QString folder = QFileInfo(index).absolutePath();
    Window w;
    w.openProject(index);
    const QString words = encryptByHand(w, QString());
    QString why;
    const ServerKey tablet = strangersCard(QS("dev-tablet"), QS("Tablet")), editor = strangersCard(QS("dev-editor"), QS("Laptop of my editor"));
    pk::writeFiles(folder, pk::letIn(folder, tablet, pk::Right::Own, &why), &why);
    pk::writeFiles(folder, pk::letIn(folder, editor, pk::Right::Reader, &why), &why);
    const Recipients before = settingsOf(folder).recipients;
    const auto choose = [](QWidget *d, const QString &name) {
        auto *list = d->findChild<QTreeWidget *>(QS("accessList"));
        for (int i = 0; i < list->topLevelItemCount(); ++i)
            if (list->topLevelItem(i)->text(0).startsWith(name)) {
                list->setCurrentItem(list->topLevelItem(i));
                return true;
            }
        return false;
    };
    bool done = false;
    next(QS("projectAccess"), [&](QWidget *d) {
        auto *lets = d->findChild<QCheckBox *>(QS("accessLetsIn"));
        auto *remove = d->findChild<QPushButton *>(QS("accessRemove"));
        check(d->findChild<QTreeWidget *>(QS("accessList"))->topLevelItemCount() == 3 && !lets->isEnabled() && !remove->isEnabled(), QS("three devices, and nothing to change until one is chosen"));
        check(choose(d, pk::ownCard().name) && !remove->isEnabled() && !lets->isEnabled(), QS("this device cannot take itself off"));
        check(choose(d, QS("Tablet")) && remove->isEnabled() && !lets->isEnabled() && lets->isChecked(), QS("a device of the writer's own always may let in others"));
        check(choose(d, QS("Laptop")) && remove->isEnabled() && lets->isEnabled() && !lets->isChecked(), QS("somebody else's may not, until it is ticked"));
        lets->click();
        check(pk::read(folder).find(editor.fingerprint)->right == pk::Right::LetsIn && lets->isChecked() && settingsOf(folder).recipients == before, QS("ticked: it may, and no other file was changed"));
        shot(d, QS("devices"));
        next(QS("accessRemoveAsk"), [&](QWidget *q) {
            shot(q, QS("devices-remove"));
            for (QAbstractButton *b : static_cast<QMessageBox *>(q)->buttons())
                if (static_cast<QMessageBox *>(q)->buttonRole(b) == QMessageBox::AcceptRole)
                    b->click();
        });
        remove->click();
        done = true;
    });
    projectSwitches().showAccess();
    check(until([&] { return done && settingsOf(folder).recipients.writer != before.writer && w.project() && !QApplication::activeModalWidget(); }), QS("Remove...: the project has a new key"));
    QTest::qWait(200);
    const pk::Info now = pk::read(folder);
    check(!now.find(editor.fingerprint) && now.find(tablet.fingerprint) && now.removed == QStringList{editor.fingerprint}, QS("the device is off the list, the tablet stays"));
    check(textOf(w.project()).contains(QLatin1String("Secretword")) && settingsOf(folder).converting.isEmpty(), QS("the project is open again"));
    check(pk::wordsOpen(pk::projectFileOf(folder), words) && settingsOf(folder).recipients.recovery == before.recovery, QS("the sheet stays valid"));
}

static void copies(const QString &W)
{
    std::printf("== Save As, and a project in Scrivener format\n");
    const QString index = make(W, QS("My Novel"), QS("The first book. Secretword"));
    const QString folder = QFileInfo(index).absolutePath();
    Window w;
    w.openProject(index);
    const QString first = encryptByHand(w, QString());
    QString err, second;
    // as Save As does it (its window for the file is the system's)
    auto copy = scrivener::copyAsQuillbinder(w.project(), W, QS("Second Novel"), &err);
    check(copy && settingsOf(copy->folderPath()).keySet == settingsOf(folder).keySet, QS("(a copy)"), err);
    if (!copy)
        return;
    copy->setTitle(QS("Second Novel"));
    copy->save(&err);
    const QString place = copy->folderPath();
    next(QS("recoverySheet"), [&](QWidget *s) { second = finishSheet(s); });
    check(ui::ownKeysForCopy(&w, copy, &err) && copy, QS("the copy gets a sheet of its own"), err);
    check(copy && textOf(copy.get()).contains(QLatin1String("Secretword")) && plainFiles(place).isEmpty(), QS("... and opens"));
    const ProjectSettings a = settingsOf(folder), b = settingsOf(place);
    check(a.keySet != b.keySet && a.recipients.writer != b.recipients.writer && a.recipients.recovery != b.recipients.recovery && first != second && b.converting.isEmpty(),
          QS("... with another key: who opens one of the two does not open the other"));
    check(pk::wordsOpen(pk::projectFileOf(place), second) && !pk::wordsOpen(pk::projectFileOf(place), first) && pk::wordsOpen(pk::projectFileOf(folder), first), QS("each has its words"));
    QStringList ids;
    QDirIterator it(place, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    const QStringList oldIds = messageKeyIds(folder + QS("/project.qbx"));
    while (it.hasNext())
        for (const QString &id : messageKeyIds(it.next()))
            if (oldIds.contains(id))
                ids << it.filePath();
    check(!oldIds.isEmpty() && ids.isEmpty(), QS("no file of the copy opens with the original's keys"), ids.join(QLatin1Char(' ')));
    copy.reset();
    copy = scrivener::copyAsQuillbinder(w.project(), W, QS("Third Novel"), &err);
    const QString third = copy ? copy->folderPath() : QString();
    next(QS("recoverySheet"), [&](QWidget *s) { s->findChild<QPushButton *>(QS("sheetCancel"))->click(); });
    check(!ui::ownKeysForCopy(&w, copy, &err) && !copy && !third.isEmpty() && !QFileInfo::exists(third) && QFileInfo::exists(folder), QS("turned away from the sheet: no copy is left"), err);
    w.closeProject();
    // Scrivener format: only the backups
    auto plain = Project::open(make(W, QS("Scriv Source"), QS("A book for Scrivener. Secretword")), &err);
    auto wc = scrivener::convertToScrivener(plain.get(), W + QS("/Scriv Book.scriv"), &err);
    check(wc != nullptr, QS("(a project in Scrivener format)"), err);
    const QString scriv = wc ? wc->scrivenerPath : QString();
    wc.reset();
    plain.reset();
    if (scriv.isEmpty() || !w.openProject(scriv) || !w.project())
        return check(false, QS("(it opens)"));
    QString sheetWords;
    next(QS("recoverySheet"), [&](QWidget *s) { sheetWords = finishSheet(s); });
    check(projectSwitches().setBackupsEncrypted(true, &err) && backupsEncrypted(w.project()) && !w.project()->isEncrypted(), QS("Encrypted backups alone: a sheet for them"), err);
    QString made;
    check(backup::backupProject(w.project(), W + QS("/backups"), 3, &made, &err) && made.endsWith(QLatin1String(".zip")), QS("a backup"), err);
    const backup::Locked l = backup::lockedBackup(made);
    check(l.is && l.sheet == pk::read(w.project()->folderPath()).sheet, QS("... is locked, and says which sheet opens it"));
    KeyRing ring;
    check(pk::unlockRecovery(ring, l.recoveryKey, sheetWords, nullptr, &err), QS("... with the words of the sheet"), err);
    std::printf("      backup: %s\n", qPrintable(made));
}

// ---- another device: a run of its own

static int otherDevice(const QStringList &a)
{
    // <project index> <backup> <words> <wrong words>
    Window w;
    const QString index = a.value(0), zip = a.value(1), words = a.value(2), wrong = a.value(3);
    next(QS("recoveryWords"), [&](QWidget *d) {
        shot(d, QS("other-open"));
        d->findChild<QPlainTextEdit *>(QS("wordsEdit"))->setPlainText(wrong);
        d->findChild<QPushButton *>(QS("wordsGo"))->click();
        check(d->isVisible() && !d->findChild<QLabel *>(QS("wordsSaid"))->text().isEmpty(), QS("another device: the words of another project do not open it"));
        static_cast<QDialog *>(d)->reject();
    });
    check(!w.openProject(index) && !w.project(), QS("another device: without the words the project stays closed"));
    next(QS("recoveryWords"), [&](QWidget *d) {
        d->findChild<QPlainTextEdit *>(QS("wordsEdit"))->setPlainText(words);
        d->findChild<QPushButton *>(QS("wordsGo"))->click();
    });
    check(w.openProject(index) && textOf(w.project()).contains(QLatin1String("Secretword")), QS("another device: the right words open it"));
    const QString folder = QFileInfo(index).absolutePath();
    check(pk::read(folder).devices.size() == 2 && pk::read(folder).here == pk::Right::Own, QS("another device: ... and it is in the project's list now, as one of the writer's own"));
    w.closeProject();
    KeyRing::device().lockAll();
    check(w.openProject(index) && w.project(), QS("another device: from then on without a question"));
    return failures;
}

static int backupDevice(const QStringList &a)
{
    Window w;
    const QString plain = make(a.value(4), QS("Something else"), QS("x"));
    w.openProject(plain);
    qputenv("QB_NO_DIALOGS", "1");
    next(QS("recoveryWords"), [&](QWidget *d) {
        shot(d, QS("other-restore"));
        d->findChild<QPlainTextEdit *>(QS("wordsEdit"))->setPlainText(a.value(2));
        d->findChild<QPushButton *>(QS("wordsGo"))->click();
    });
    check(w.restoreBackupFile(a.value(1)), QS("a device with nothing but the backup: the words restore it"), w.lastRestoreText());
    check(w.openProject(w.lastRestoredProject()) && textOf(w.project()).contains(QLatin1String("Secretword")), QS("... and the restored project opens without a question"));
    return failures;
}

static int runDevice(const QString &W, const QString &name, const QStringList &args)
{
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString home = W + QLatin1Char('/') + name;
    for (const char *d : {"data", "config"})
        QDir().mkpath(home + QLatin1Char('/') + QLatin1String(d));
    env.insert(QS("QB_V0113U_HOME"), home);
    p.setProcessEnvironment(env);
    p.setProcessChannelMode(QProcess::ForwardedChannels);
    p.start(QCoreApplication::applicationFilePath(), QStringList{outDir} + args);
    p.waitForFinished(100000);
    return p.exitStatus() == QProcess::NormalExit ? p.exitCode() : 1;
}

static void other(const QString &W)
{
    std::printf("== the words on another device\n");
    const QString index = make(W, QS("My Novel"), QS("The first book. Secretword"));
    const QString folder = QFileInfo(index).absolutePath();
    QString words, err, made;
    {
        Window w;
        w.openProject(index);
        words = encryptByHand(w, QString());
        check(backup::backupProject(w.project(), W + QS("/backups"), 3, &made, &err), QS("(a backup)"), err);
    }
    const QStringList args = {QDir(folder).filePath(QS("project.qbx")), made, words, QS("abacus abdomen abdominal abide abiding ability"), W + QS("/there")};
    failures += runDevice(W, QS("tablet"), QStringList{QS("--other")} + args);
    failures += runDevice(W, QS("laptop"), QStringList{QS("--backup")} + args);
    check(pk::open(folder) == Access::Ready && pk::read(folder).devices.size() == 2, QS("the first device opens it as before"));
}

int main(int argc, char **argv)
{
    QTemporaryDir own;
    const QString home = qEnvironmentVariable("QB_V0113U_HOME", own.path());
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + QS("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home + QS("/data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home + QS("/run")).toUtf8());
    QDir().mkpath(home + QS("/run"));
    QFile::setPermissions(home + QS("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_TEST_KEYSTORE", (QS("file:") + home + QS("/store")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    QCoreApplication::setOrganizationName(QS("QuillbinderV0113uTest"));
    QCoreApplication::setApplicationName(QS("QuillbinderV0113uTest"));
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
    const QStringList args = app.arguments();
    if (args.value(2) == QLatin1String("--other") || args.value(2) == QLatin1String("--backup")) {
        pk::setOwnCard(QS("dev-other"), QS("Tablet"), {});
        return args.value(2) == QLatin1String("--other") ? otherDevice(args.mid(3)) : backupDevice(args.mid(3));
    }
    pk::setOwnCard(QS("dev-pc"), QS("Workstation"), {});
    const QString only = qEnvironmentVariable("QB_V0113U_PART");
    const struct { const char *name; void (*run)(const QString &); } parts[] = {{"encrypt", encrypt}, {"words", words}, {"devices", devices}, {"copies", copies}, {"other", other}};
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
