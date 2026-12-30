// What the suites of the encrypted project's windows share (0.113.0): a project, the main window, the recovery sheet as a writer uses it.
// Used by v0113u (a key for every project) and v0113c (Change Over...). `kSuite`: the begin of the pictures' names, defined before the include.
#include "test_program.h"

#include "core/Backup.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Paths.h"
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
#include <QFileDialog>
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

static void shot(QWidget *w, const QString &name) { w->grab().save(outDir + QLatin1Char('/') + QLatin1String(kSuite) + QLatin1Char('-') + name + QS(".png")); }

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

