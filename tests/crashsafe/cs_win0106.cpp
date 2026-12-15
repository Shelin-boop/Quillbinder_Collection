// The system test's own cases of Windows 0.106.0 (item 305): Windows' own windows as a writer meets them. The system test swaps in Qt's
// own file windows on Windows for its other cases (tests/crashsafe_tests.cpp, AA_DontUseNativeDialogs); these cases switch Windows' own
// back on, as the program has them, and answer them through UI Automation (plat::uiaStart: the file name typed into the window's field,
// its button pressed), as a writer types and clicks:
//   W-O01  File > Open Project: Windows' Open window, a project's file name typed, Open: the project opens
//   W-O02  File > Save As: Windows' Save window, a new name typed, Save: the copy is written and opened
//   W-O03  File > Options > Backups, Choose...: Windows' folder window, a folder typed, Select Folder: the backup folder is that folder
// File > Print through Windows' own print window and the PDF printer: S-C05 on Windows. All three say SKIP on Linux.
#include "cs.h"
#include "AppInfo.h"

#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"

#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>

namespace cs {

using namespace qb;

namespace {

// Windows' own windows for this case (the program's way), Qt's own again at the end (the other cases' way)
struct NativeWindows {
    NativeWindows() { QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, false); }
    ~NativeWindows() { QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, plat::isWindows); }
};

QString native(const QString &path) { return QDir::toNativeSeparators(path); }

// the field of a file window's name: "File name:" (1148) in its combo box, also as the window's own host of it
const char *kNameField = "1148|FileNameControlHost";

bool driveWhile(const QString &title, const QStringList &steps, const std::function<void()> &open, QStringList *seen, QString *why)
{
    plat::UiaRun *run = plat::uiaStart(title, steps, 20000);
    open();
    settle(800);
    return plat::uiaFinish(run, seen, why);
}

} // namespace

// ================================================================ W-O01 Windows' own Open window
void caseWO01()
{
    if (!plat::isWindows) {
        std::printf("SKIP  a case of Windows' own\n");
        return;
    }
    NativeWindows nw;
    qunsetenv("QB_NO_DIALOGS");   // (the program's windows are the point)
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w->project())
        return;
    const QString other = fixtureCopy(QStringLiteral("fx1-scriv"));
    QString scrivx;
    for (const QFileInfo &fi : QDir(other).entryInfoList({QStringLiteral("*.scrivx")}, QDir::Files))
        scrivx = fi.absoluteFilePath();
    const QList<QWidget *> before = QApplication::topLevelWidgets();
    QStringList seen;
    QString why;
    // (the name typed into the field and Enter, as a writer does it; a pressed Open let the window close with no name on Windows'
    // runners)
    const bool driven = driveWhile(QStringLiteral(".*"), {QStringLiteral("edit:%1=%2").arg(QLatin1String(kNameField), native(scrivx)),
                                                          QStringLiteral("enter:%1").arg(QLatin1String(kNameField))},
                                   [&] { chooseByMenu(w, QStringLiteral("openProject")); }, &seen, &why);
    fact(QStringLiteral("W-O01 the Open window"), seen.join(QLatin1String(" | ")));
    check(driven, QStringLiteral("item 305: File > Open Project shows Windows' own Open window, which takes a file name and Open"), why);
    bool opened = false;
    // (Windows 0.106.0: the .scriv opens in this window as a working copy in the data folder, whose own folder is not the .scriv;
    // the project counts by the folder it shows, its .scriv included, the paths compared as Windows does)
    auto isOther = [&other](Project *p) {
        if (!p)
            return false;
        const QString o = QDir::cleanPath(QDir::fromNativeSeparators(other));
        for (const QString &f : {p->folderPath(), p->scrivenerPath, p->displayFolder()})
            if (!f.isEmpty() && QDir::cleanPath(QDir::fromNativeSeparators(f)).startsWith(o, plat::isWindows ? Qt::CaseInsensitive : Qt::CaseSensitive))
                return true;
        return false;
    };
    waitFor([&] {
        for (QWidget *t : QApplication::topLevelWidgets())
            if (auto *m = qobject_cast<MainWindow *>(t); m && m != w && m->project() && !before.contains(m))
                opened = true;
        return opened || isOther(w->project());
    }, 30000);
    fact(QStringLiteral("W-O01 the window's project now"),
         w->project() ? w->project()->displayFolder() + QStringLiteral(" (Scrivener: ") + w->project()->scrivenerPath + QLatin1Char(')') : QStringLiteral("(none)"));
    check(opened || isOther(w->project()), QStringLiteral("item 305: ... and the chosen project opens"));
    qputenv("QB_NO_DIALOGS", "1");
    for (QWidget *t : QApplication::topLevelWidgets())
        if (auto *m = qobject_cast<MainWindow *>(t); m && m != w && !before.contains(m)) {
            finishProject(m);
            dropWindow(m);
        }
    finishProject(w);
    dropWindow(w);
}

// ================================================================ W-O02 Windows' own Save window
void caseWO02()
{
    if (!plat::isWindows) {
        std::printf("SKIP  a case of Windows' own\n");
        return;
    }
    NativeWindows nw;
    qunsetenv("QB_NO_DIALOGS");
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w->project())
        return;
    const QString target = ctx().work + QStringLiteral("/saved-as/My Copy");
    QDir().mkpath(QFileInfo(target).absolutePath());
    QStringList seen;
    QString why;
    // (a question of the program after the window, such as "open the copy?", is answered with its default; its text is kept:
    // Windows 0.106.0, the copy was not written and what the program said was answered away unread)
    BoxText said;
    answerBoxLater(4000, QMessageBox::Yes, &said);
    const bool driven = driveWhile(QStringLiteral(".*"), {QStringLiteral("edit:%1=%2").arg(QLatin1String(kNameField), native(target)),
                                                          QStringLiteral("enter:%1").arg(QLatin1String(kNameField))},
                                   [&] { chooseByMenu(w, QStringLiteral("saveAs")); }, &seen, &why);
    fact(QStringLiteral("W-O02 the Save window"), seen.join(QLatin1String(" | ")));
    fact(QStringLiteral("W-O02 a box of the program answered"), said.isEmpty() ? QStringLiteral("(none)") : said.left(300));
    {
        // (a probe of the steps: what QFileDialog itself returns with them, without the program around it; Windows 0.106.0: with the
        // program's own title, start name and file types, so that a difference shows)
        QStringList seen2;
        QString why2, got;
        const QString probe = ctx().work + QStringLiteral("/saved-as/Probe Name");
        driveWhile(QStringLiteral(".*"), {QStringLiteral("edit:%1=%2").arg(QLatin1String(kNameField), native(probe)),
                                          QStringLiteral("enter:%1").arg(QLatin1String(kNameField))},
                   [&] {
                       QTimer::singleShot(0, [&] {
                           const QString own = QObject::tr("%1 Project (*.qbx)").arg(QStringLiteral(QB_APP_NAME));
                           QString selected = own;
                           got = QFileDialog::getSaveFileName(w, QStringLiteral("Save As"), ctx().work + QStringLiteral("/fx1-qb/Novel.qbx"),
                                                              own + QStringLiteral(";;Scrivener 3 Project (*.scriv)"), &selected);
                           got += QStringLiteral(" [type: ") + selected + QLatin1Char(']');
                       });
                   },
                   &seen2, &why2);
        waitFor([&] { return !got.isNull(); }, 20000);
        fact(QStringLiteral("W-O02 probe: QFileDialog returned"), got.isNull() ? QStringLiteral("(nothing yet)") : (got.isEmpty() ? QStringLiteral("(empty)") : got));
    }
    check(driven, QStringLiteral("item 305: File > Save As shows Windows' own Save window, which takes a name and Save"), why);
    QStringList written, boxes;
    waitFor([&] {
        written.clear();
        for (const QFileInfo &fi : QDir(QFileInfo(target).absolutePath()).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot))
            written << fi.fileName();
        for (QWidget *t : QApplication::topLevelWidgets())   // (what the program said meanwhile: a box of its own)
            if (auto *box = qobject_cast<QMessageBox *>(t); box && box->isVisible() && !boxes.contains(box->text()))
                boxes << box->text().left(300);
        return !written.isEmpty();
    }, 30000);
    fact(QStringLiteral("W-O02 written"), written.join(QLatin1String(", ")));
    fact(QStringLiteral("W-O02 the window's project now"), w->project() ? w->project()->displayFolder() : QStringLiteral("(none)"));
    if (!boxes.isEmpty())
        fact(QStringLiteral("W-O02 the program said"), boxes.join(QLatin1String(" | ")));
    check(!written.isEmpty() && written.join(QLatin1Char(' ')).contains(QLatin1String("My Copy")), QStringLiteral("item 305: ... and the copy is written under the typed name"),
          written.join(QLatin1String(", ")));
    qputenv("QB_NO_DIALOGS", "1");
    closeDialogsLater(50);
    settle(300);
    for (QWidget *t : QApplication::topLevelWidgets())
        if (auto *m = qobject_cast<MainWindow *>(t); m && m != w) {
            finishProject(m);
            dropWindow(m);
        }
    finishProject(w);
    dropWindow(w);
}

// ================================================================ W-O03 Windows' own folder window
void caseWO03()
{
    if (!plat::isWindows) {
        std::printf("SKIP  a case of Windows' own\n");
        return;
    }
    NativeWindows nw;
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w->project())
        return;
    const QString folder = ctx().work + QStringLiteral("/My Backups");
    QDir().mkpath(folder);
    QString chosen;
    QStringList seen;
    QString why;
    bool driven = false, found = false;
    withModal<OptionsDialog>(400, [&](OptionsDialog *d) {
        if (auto *pages = d->findChild<QListWidget *>(QStringLiteral("optionPages")))
            for (int i = 0; i < pages->count(); ++i)
                if (pages->item(i)->text() == QLatin1String("Backup"))
                    pages->setCurrentRow(i);
        settle(400);
        for (QPushButton *b : d->findChildren<QPushButton *>())
            if (b->isVisible() && b->text().remove(QLatin1Char('&')) == QLatin1String("Choose...")) {
                found = true;
                driven = driveWhile(QStringLiteral(".*"), {QStringLiteral("edit:1152|%1|Folder:=%2").arg(QLatin1String(kNameField), native(folder)), QStringLiteral("invoke:1")},
                                    [&] { b->click(); }, &seen, &why);
                break;
            }
        for (QLineEdit *le : d->findChildren<QLineEdit *>())
            if (le->isVisible() && QDir::fromNativeSeparators(le->text()).endsWith(QLatin1String("My Backups")))
                chosen = le->text();
        d->reject();
    });
    chooseByMenu(w, QStringLiteral("options"));
    settle(1500);
    fact(QStringLiteral("W-O03 the folder window"), seen.join(QLatin1String(" | ")));
    check(found, QStringLiteral("(File > Options shows the backup folder's Choose... button)"));
    check(driven, QStringLiteral("item 305: Choose... shows Windows' own folder window, which takes a folder and Select Folder"), why);
    check(!chosen.isEmpty() && QDir(chosen) == QDir(folder), QStringLiteral("item 305: ... and the backup folder field shows the chosen folder"), chosen);
    finishProject(w);
    dropWindow(w);
}

} // namespace cs
