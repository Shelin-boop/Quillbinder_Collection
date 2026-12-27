// 0.111.0 (Windows): the command "Put on the Server..." and its window. The server itself (nas-server/) is a Linux program for a
// container: the Linux line builds it and tests it with the real program (its suite of this name); here is what the writer sees on
// Windows. Checks: when the command is on, the window with one server and with two, its states, the refusal of an encrypted project,
// and the German texts of both files.
//   qb_v0111n_tests.exe <shots>
#include "core/Project.h"
#include "core/collab/PutOnServer.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncUi.h"
#include "ui/PutOnServerDialog.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>

#include <cstdio>
#include <tuple>

using namespace qb;
using namespace qb::collab;

static int failures = 0;
static QString outDir;

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail));
    }
    std::fflush(stdout);
}

static void pause(int ms)
{
    QEventLoop l;
    QTimer::singleShot(ms, &l, &QEventLoop::quit);
    l.exec();
}

static void testCommand(const QString &tmp)
{
    using namespace qb::livesync;
    std::printf("== the command and its window\n");
    FakeLiveSyncControl fake;
    setLiveSyncControl(&fake);
    QString err;
    auto project = Project::create(tmp, QStringLiteral("My Novel"), &err);
    QMainWindow win;
    LiveSyncUi ui(&win);
    win.show();
    ui.setProject(project.get());
    QAction *act = nullptr;
    for (QAction *a : ui.menu()->actions())
        if (a->objectName() == QLatin1String("lsPutOnServer"))
            act = a;
    check(act && act->text().contains(QLatin1String("Put on the Server")), QStringLiteral("the Live Sync menu has the command"));
    if (!act)
        return;
    const auto now = [&] {
        emit fake.enabledChanged();
        return act->isEnabled();
    };
    fake.on = false;
    fake.serverList = {{QStringLiteral("s1"), QStringLiteral("NAS")}};
    check(!now(), QStringLiteral("it is off while Live Sync is off"));
    fake.on = true;
    check(now(), QStringLiteral("it is on with a paired server"));
    fake.serverList.clear();
    check(!now(), QStringLiteral("... off without one"));
    fake.serverList = {{QStringLiteral("s1"), QStringLiteral("NAS")}, {QStringLiteral("s2"), QStringLiteral("Office")}};
    ProjectStatus st;
    st.valid = true;
    st.uuid = QStringLiteral("u1");
    st.folder = project->folderPath();
    st.role = ShareRole::Editor;
    fake.status.setProject(st);
    check(!now(), QStringLiteral("... off for a project that another device hosts"));
    st.role = ShareRole::Host;
    fake.status.setProject(st);
    check(now(), QStringLiteral("... on for one that this device hosts"));
    ui.setProject(nullptr);
    check(!now(), QStringLiteral("... off without a project"));
    ui.setProject(project.get());
    now();
    act->trigger();
    auto *d = win.findChild<PutOnServerDialog *>(QStringLiteral("putOnServerDialog"));
    check(d && d->isVisible() && !d->isModal(), QStringLiteral("it opens a window that does not block the program"));
    if (!d)
        return;
    auto *box = d->findChild<QComboBox *>(QStringLiteral("putServer"));
    auto *button = d->findChild<QPushButton *>(QStringLiteral("putButton"));
    auto *state = d->findChild<QLabel *>(QStringLiteral("putState"));
    auto *bar = d->findChild<QProgressBar *>(QStringLiteral("putProgress"));
    const auto shot = [&](const QString &name) {
        d->adjustSize();
        pause(80);
        d->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png"));
    };
    check(box->count() == 2 && box->isEnabled() && button->isEnabled() && !bar->isVisible(), QStringLiteral("with two servers the writer picks one"));
    shot(QStringLiteral("v0111n-put-1"));
    box->setCurrentIndex(1);
    button->click();
    check(fake.calls.last() == QStringLiteral("putonserver:%1:s2").arg(project->folderPath()), QStringLiteral("the button puts the project on that server"), fake.calls.join(QLatin1Char('\n')));
    fake.putting = QStringLiteral("u1");
    fake.putStep = 1;
    emit fake.putOnServerStep(1);
    check(!button->isEnabled() && !box->isEnabled() && bar->isVisible() && state->text().contains(QLatin1String("copying")), QStringLiteral("the window shows how far it is"), state->text());
    shot(QStringLiteral("v0111n-put-2"));
    fake.putting.clear();
    emit fake.putOnServerFinished(true, QStringLiteral("Done."));
    check(!bar->isVisible() && state->text() == QLatin1String("Done.") && !button->isEnabled(), QStringLiteral("... and that it is done"));
    d->close();
    pause(50);
    // an encrypted project: the real sentence
    fake.serverRefusal = PutOnServer::refusalText(PutOnServer::Refusal::Encrypted);
    act->trigger();
    d = win.findChild<PutOnServerDialog *>(QStringLiteral("putOnServerDialog"));
    button = d->findChild<QPushButton *>(QStringLiteral("putButton"));
    state = d->findChild<QLabel *>(QStringLiteral("putState"));
    check(state->isVisible() && state->text().contains(QLatin1String("encrypted")) && !button->isEnabled(), QStringLiteral("for an encrypted project it says why not, and the button is off"));
    shot(QStringLiteral("v0111n-put-3"));
    d->close();
    pause(50);
    QTranslator german;
    if (german.load(QStringLiteral(":/translations/quillbinder_de.qm"))) {
        qApp->installTranslator(&german);
        QStringList english;
        for (int i = 1; i <= int(PutOnServer::Refusal::OnServer); ++i)
            if (const QString t = PutOnServer::refusalText(PutOnServer::Refusal(i)); !t.contains(QStringLiteral("erver")) || t.contains(QLatin1String("The ")) || t.contains(QLatin1String("This ")))
                if (i != int(PutOnServer::Refusal::NotRunning) && i != int(PutOnServer::Refusal::NotHost))
                    english << t;
        check(english.isEmpty(), QStringLiteral("the sentences are there in German"), english.join(QLatin1Char('\n')));
        fake.serverRefusal = PutOnServer::refusalText(PutOnServer::Refusal::Encrypted);
        showPutOnServerDialog(&win, project->folderPath(), project->title());
        d = win.findChild<PutOnServerDialog *>(QStringLiteral("putOnServerDialog"));
        check(d->windowTitle() == QStringLiteral("Auf den Server legen"), QStringLiteral("the window is in German"), d->windowTitle());
        shot(QStringLiteral("v0111n-put-de"));
        d->close();
        qApp->removeTranslator(&german);
    }
    pause(50);
    setLiveSyncControl(nullptr);
}

// every text of the command and its window has its German
static void testGerman()
{
    std::printf("== the German texts\n");
    const QString src = QStringLiteral(QB_TEST_SOURCE_DIR);
    QTranslator program;
    check(program.load(QStringLiteral(":/translations/quillbinder_de.qm")), QStringLiteral("the German texts are there"));
    static const QRegularExpression call(QStringLiteral("\\b(?:tr|QT_TR_NOOP)\\(((?:\\s*\"(?:[^\"\\\\]|\\\\.)*\")+)")), piece(QStringLiteral("\"((?:[^\"\\\\]|\\\\.)*)\""));
    for (const auto &[file, context] : {std::tuple{"src/core/collab/PutOnServer.cpp", "qb::collab::PutOnServer"}, {"src/ui/PutOnServerDialog.cpp", "qb::livesync::PutOnServerDialog"}}) {
        QFile f(src + QLatin1Char('/') + QLatin1String(file));
        const QString code = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        int n = 0;
        QStringList missing;
        for (auto it = call.globalMatch(code); it.hasNext();) {
            QString text;
            for (auto p = piece.globalMatch(it.next().captured(1)); p.hasNext();)
                text += p.next().captured(1);
            text.replace(QLatin1String("\\\""), QLatin1String("\""));
            ++n;
            if (program.translate(context, text.toUtf8().constData()).isEmpty())
                missing << text;
        }
        check(n > 1 && missing.isEmpty(), QStringLiteral("%1: %2 texts").arg(QLatin1String(file)).arg(n), missing.join(QLatin1Char('\n')));
    }
}

int main(int argc, char **argv)
{
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_SKIP_FIRST_START", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0111nTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0111nTest"));
    QApplication app(argc, argv);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::tempPath();
    QDir().mkpath(outDir);
    QTemporaryDir tmp;
    testCommand(tmp.path() + QStringLiteral("/command"));
    testGerman();
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
