// The system test, stage 2: helpers shared by the system, usability and whole-program cases.
#include "cs.h"

#include "core/Zip.h"
#include "ui/BinderPanel.h"
#include "ui/EditorPane.h"
#include "ui/MainWindow.h"
#include "ui/TextEditor.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDialog>
#include <QFileDialog>
#include <QInputDialog>
#include <QPdfDocument>
#include <utility>
#include <QFileInfo>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QRegularExpression>
#include <QTest>
#include <QTreeView>

namespace cs {

using namespace qb;

bool menuPath(MainWindow *w, const QString &path)
{
    return chooseMenu(w, path.split(QStringLiteral(" > ")));
}

static QString plainLabel(QString t)
{
    return t.remove(QLatin1Char('&')).trimmed();
}

void clickLater(int ms, const QString &buttonText, int tries)
{
    QTimer::singleShot(ms, qApp, [buttonText, tries] {
        for (QWidget *tl : QApplication::topLevelWidgets()) {
            auto *d = qobject_cast<QDialog *>(tl);
            if (!d || !d->isVisible())
                continue;
            for (QAbstractButton *b : d->findChildren<QAbstractButton *>())
                if (b->isVisible() && b->isEnabled() && plainLabel(b->text()).contains(buttonText, Qt::CaseInsensitive)) {
                    note(QStringLiteral("(%1: %2) %3").arg(d->objectName().isEmpty() ? d->windowTitle() : d->objectName(), plainLabel(b->text()),
                                                         qobject_cast<QMessageBox *>(d) ? qobject_cast<QMessageBox *>(d)->text().left(120) : QString()));
                    b->click();
                    return;
                }
        }
        if (tries > 0)
            clickLater(150, buttonText, tries - 1);
        else
            note(QStringLiteral("(no window with a button \"%1\" came)").arg(buttonText));
    });
}

void answerBoxLater(int ms, QMessageBox::StandardButton button, BoxText *text)
{
    std::shared_ptr<bool> alive = text ? text->alive : nullptr;
    withModal<QMessageBox>(ms, [button, text, alive](QMessageBox *b) {
        if (text)
            *text = b->text();
        if (QAbstractButton *x = b->button(button))
            x->click();
        else if (button == QMessageBox::Cancel || button == QMessageBox::No)
            b->reject();
        else
            b->accept();
    }, 100, alive);
}

void formatQuestionLater(int ms, const QString &path)
{
    const bool scriv = path.endsWith(QLatin1String(".scriv"));
    withModal<QInputDialog>(ms, [scriv](QInputDialog *d) {
        for (const QString &item : d->comboBoxItems())
            if (item.contains(QLatin1String("(*.scriv)")) == scriv) {
                d->setTextValue(item);
                break;
            }
        d->accept();
    });
}

void fileDialogLater(int ms, const QString &path, bool *asked)
{
    withModal<QFileDialog>(ms, [path, asked](QFileDialog *fd) {
        if (asked)
            *asked = true;
        const QFileInfo fi(path);
        if (fi.isDir()) {
            fd->setDirectory(path);
            fd->selectFile(path);
            // 0.64.2: the same for a folder: the name field (focused) keeps what it had otherwise
            if (auto *name = fd->findChild<QLineEdit *>(QStringLiteral("fileNameEdit")); name && fd->fileMode() == QFileDialog::Directory)
                name->setText(path);
        } else {
            fd->setDirectory(fi.absolutePath());
            fd->selectFile(path);
            // 0.64.2: Qt does not change the name field while it has the focus (a save dialog gives it the
            // focus), so the suggested name stayed and S-C01 waited for a file under another name
            if (auto *name = fd->findChild<QLineEdit *>(QStringLiteral("fileNameEdit")))
                name->setText(fd->fileMode() == QFileDialog::ExistingFiles || fd->acceptMode() == QFileDialog::AcceptOpen
                                  ? path : fi.fileName());
        }
        static_cast<QDialog *>(fd)->accept();
    }, 150);   // up to about 22 s: the menus are opened by mouse first (shakedown 2026-11-09)
}

void closeDialogsLater(int ms)
{
    QTimer::singleShot(ms, qApp, [] {
        for (QWidget *tl : QApplication::topLevelWidgets())
            if (auto *d = qobject_cast<QDialog *>(tl); d && d->isVisible())
                d->reject();
    });
}

BinderPanel *binderOf(MainWindow *w)
{
    return w ? w->findChild<BinderPanel *>() : nullptr;
}

void selectItems(MainWindow *w, const QList<BinderItem *> &items)
{
    if (BinderPanel *bp = binderOf(w)) {
        bp->select(items, true);
        bp->tree()->setFocus(Qt::OtherFocusReason);
        settle(150);
    }
}

QString projectPathOf(Project *p)
{
    if (!p)
        return QString();
    return p->scrivenerPath.isEmpty() ? p->indexPath() : p->scrivenerPath;
}

MainWindow *reopenWindow(MainWindow *w)
{
    if (!w || !w->project())
        return w;
    const QString path = projectPathOf(w->project());
    QString err;
    w->project()->save(&err);
    w->closeProject();
    settle(400);
    dropWindow(w);
    return openWindow(path);
}

QString docText(Project *p, BinderItem *it)
{
    return p && it ? rawText(p->docs()->text(it->id)) : QString();
}

QString pdfToText(const QString &pdf, bool layout)
{
    // (Windows 0.106.0, item 305) Windows' machines have no pdftotext either: Qt PDF there too, as on a tablet (it was empty there,
    // and the cases that read a PDF's text could not pass on Windows)
    // (from the Android copy; one harness since Android 0.100.0) a tablet has no pdftotext (poppler-utils): Qt PDF (the
    // APK has it) reads the text, page by page with a form feed between pages as pdftotext writes it; "layout"
    // (pdftotext's columns) has no counterpart there and gives the same text
    Q_UNUSED(layout)
    QPdfDocument doc;
    if (doc.load(pdf) != QPdfDocument::Error::None)
        return QString();
    QStringList pages;
    for (int i = 0; i < doc.pageCount(); ++i)
        pages << doc.getAllText(i).text().replace(QLatin1String("\r\n"), QLatin1String("\n")).replace(QLatin1Char('\r'), QLatin1Char('\n'));
    const QString t = pages.join(QChar(0x0C));
    // 0.64.2: typographic ligatures ("ﬁ", "ﬂ") as their letters, so that words are found
    QString out = t;
    for (const auto &pr : {std::pair<ushort, const char *>{0xFB00, "ff"}, {0xFB01, "fi"}, {0xFB02, "fl"}, {0xFB03, "ffi"}, {0xFB04, "ffl"}, {0xFB05, "st"}, {0xFB06, "st"}})
        out.replace(QChar(pr.first), QLatin1String(pr.second));
    return out;
}

QByteArray zipFile(const QString &zip, const QString &name)
{
    ZipReader z(zip);
    return z.fileData(name);
}

QString variant()
{
    return qEnvironmentVariable("QB_CS_VARIANT");
}

// (Android 0.110.0) Until Android 0.106.0 rc2 every sub-run went this way. Since then subCase is a second process in a fresh home, and
// five cases of Android only (A-A01, A-R03, A-U01, A-E01, A-C01) went with it: their second half found none of the first one's data
// (no model, no passphrase, no crash of the app's own), and nobody looked at what it answered: A-R03 was "clean" while Qwen3
// translated nothing (run 51489782746).
void nextStart(const QString &variantName, bool keepData)
{
    QStringList fields = {variantName};
    if (keepData)
        fields << QStringLiteral("QB_ST_KEEP_DATA=1");
    QFile f(ctx().dir + QStringLiteral("/subcases.txt"));
    const QByteArray line = (fields.join(QLatin1Char('\t')) + QLatin1Char('\n')).toUtf8();
    check(f.open(QIODevice::Append | QIODevice::Text) && f.write(line) == line.size(),
          QStringLiteral("(the next start, %1@%2, is asked of the script)").arg(ctx().id, variantName), f.errorString());
}

int subCase(const QString &variantName, const QMap<QString, QString> &env, QString *summary)
{
    // (Android 0.106.0, items 341 to 344) on a tablet too: the sub-run is a second process of the app, started through its launcher
    // (tests/android/childrun.h) in a fresh home (the child takes its settings and data from HOME, st_android.cpp), and the case
    // waits for it as on Linux. Before, the script ran it after the case as a case of its own, "<case>@<variant>", and the case
    // went on as if it had passed.
    QString dir = ctx().dir + QStringLiteral("/variant-") + variantName;
    // (Windows 0.106.0, item 303) a variant's name may hold ":" ("kill:text:0"), which no Windows folder name can: "-" there, as
    // faultEnv names the same folder (Android 0.106.0: the tablet's shared storage, where the case's folder is, refuses it too)
    dir = ctx().dir + QStringLiteral("/variant-") + QString(variantName).replace(QLatin1Char(':'), QLatin1Char('-'));
    QDir(dir).removeRecursively();
    QDir().mkpath(dir);
    const QString home = dir + QStringLiteral("/home");
    QDir().mkpath(home);
    QProcess pr;
    QProcessEnvironment pe = QProcessEnvironment::systemEnvironment();
    pe.insert(QStringLiteral("HOME"), home);
    pe.insert(QStringLiteral("XDG_RUNTIME_DIR"), home);
    pe.remove(QStringLiteral("XDG_CONFIG_HOME"));
    pe.remove(QStringLiteral("XDG_DATA_HOME"));
    pe.insert(QStringLiteral("QB_CS_VARIANT"), variantName);
    for (auto i = env.begin(); i != env.end(); ++i)
        if (i.value().isNull())
            pe.remove(i.key());
        else
            pe.insert(i.key(), i.value());
    pr.setProcessEnvironment(pe);
    pr.setProcessChannelMode(QProcess::MergedChannels);
    pr.setStandardOutputFile(dir + QStringLiteral("/case.log"));
    pr.start(plat::programPath(QString()), {QStringLiteral("--qb-harness"), QStringLiteral("--case"), ctx().id, dir});
    step(QStringLiteral("variant %1 in a fresh home").arg(variantName));
    if (!pr.waitForStarted(10000))
        return -1;
    // (Android 0.109.0) up to 30 min: C-34e's encrypted saves under faults take about 20 min on an emulated tablet (the case's own
    // time limit is the script's; the 10 min before stopped the sub-run halfway, the full run of 2026-12-20 on 7d91b94)
    waitFor([&pr] { return pr.state() == QProcess::NotRunning; }, 1800000);
    if (pr.state() != QProcess::NotRunning) {
        pr.kill();
        pr.waitForFinished(5000);
    }
    const QString log = readText(dir + QStringLiteral("/case.log"));
    static const QRegularExpression re(QStringLiteral("\\n(\\d+) failure\\(s\\)"));
    const auto m = re.match(log);
    QStringList fails;
    for (const QString &l : log.split(QLatin1Char('\n')))
        if (l.startsWith(QLatin1String("FAIL")))
            fails << l.left(200);
    if (summary)
        *summary = fails.join(QLatin1Char('\n'));
    return m.hasMatch() ? m.captured(1).toInt() : -1;
}

bool realDrag(QWidget *from, const QPoint &a, QWidget *to, const QPoint &b)
{
    const QPoint ga = from->mapToGlobal(a), gb = to->mapToGlobal(b);
    // (from the Android copy) a tablet has no X server to drag through, and a drag started inside the test would wait for
    // the platform's own touches: the cases record it as not done
    Q_UNUSED(ga)
    Q_UNUSED(gb)
    return false;
    QProcess x;
    const QPoint mid = (ga + gb) / 2;
    x.start(QStringLiteral("xdotool"), {QStringLiteral("mousemove"), QString::number(ga.x()), QString::number(ga.y()), QStringLiteral("sleep"), QStringLiteral("0.2"),
                                        QStringLiteral("mousedown"), QStringLiteral("1"), QStringLiteral("sleep"), QStringLiteral("0.2"),
                                        QStringLiteral("mousemove"), QString::number(ga.x() + 12), QString::number(ga.y() + 12), QStringLiteral("sleep"), QStringLiteral("0.3"),
                                        QStringLiteral("mousemove"), QString::number(mid.x()), QString::number(mid.y()), QStringLiteral("sleep"), QStringLiteral("0.3"),
                                        QStringLiteral("mousemove"), QString::number(gb.x()), QString::number(gb.y()), QStringLiteral("sleep"), QStringLiteral("0.4"),
                                        QStringLiteral("mouseup"), QStringLiteral("1")});
    if (!x.waitForStarted(5000))
        return false;
    waitFor([&x] { return x.state() == QProcess::NotRunning; }, 15000);
    settle(400);
    return x.exitCode() == 0;
}

QPoint binderPoint(MainWindow *w, BinderItem *it)
{
    BinderPanel *bp = binderOf(w);
    if (!bp || !it)
        return QPoint(-1, -1);
    bp->reveal(it);
    const QModelIndex ix = w->project()->model()->indexFor(it);
    bp->tree()->scrollTo(ix);
    settle(80);
    return bp->tree()->visualRect(ix).center();
}

void typeInto(QWidget *w, const QString &text)
{
    keysInto(w, text);
    settle(100);
}

} // namespace cs
