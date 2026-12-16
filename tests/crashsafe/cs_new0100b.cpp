// The system test, 0.100.0: Speech Transcription 1.11 and the add-on "Transcription Model", the mind map's wheel and right button, the
// full text of a cut-off message, the program's own parts and the spelling dictionaries that are downloaded when needed.
//   S-R06  record only, Transcribe struck through without the model (its click opens the download window), a failed transcription keeps
//          the recording, Cancel, then the text
//   S-R07  the add-on "Transcription Model" installed from a package, a model file checked in a process of its own (a bad one refused),
//          the add-on switched off and on in the Add-on Manager
//   S-I13  the mind map with the real mouse (the X server's events): the wheel zooms around the pointer, the right button held and
//          moved moves the map, a right click opens the menu at the release, the left drag draws the selection box
//   S-I14  a new note being edited, then Undo (the keys and Edit > Undo), many times (the path of S-I06's crash)
//   U-30   a message cut off in the footer and under the binder opens in full, with Copy and Close
//   S-A09  a part of the program switched off in the Add-on Manager: its commands are gone after a restart, and back (three starts)
//   S-A10  a spelling dictionary offered, No, then Yes: downloaded from a local server, installed; removed in the Add-on Manager
#include "cs.h"
#include "../speech_test_model.h"

#include "compile/PluginManager.h"
#include "core/Addons.h"
#include "core/AiCatalog.h"
#include "core/Dictionaries.h"
#include "core/MindMap.h"
#include "tools/ToolApi.h"
#include "ui/AddonDialogs.h"
#include "ui/AiModelWindow.h"
#include "ui/BarDock.h"
#include "ui/SideBar.h"
#include "ui/EditorPane.h"
#include "ui/FooterStatus.h"
#include "ui/FullMessageDialog.h"
#include "ui/GripBar.h"
#include "ui/Inspector.h"
#include "ui/MainWindow.h"
#include "ui/MessageLine.h"
#include "ui/MindMapDoc.h"
#include "ui/MindMapScene.h"
#include "ui/MindMapUi.h"
#include "ui/MindMapView.h"
#include "ui/OptionsDialog.h"
#include "ui/TextEditor.h"
#include "ui/ToolHost.h"
#include "ui/ToolbarConfig.h"

#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QToolButton>
#include <QTreeWidget>
#include <QUndoStack>
#include <QtEndian>

#include <cmath>

namespace cs {

using namespace qb::mindmap;

namespace {

bool callBool(QObject *o, const char *slot)
{
    bool r = false;
    if (o)
        QMetaObject::invokeMethod(o, slot, Qt::DirectConnection, Q_RETURN_ARG(bool, r));
    return r;
}

QString callString(QObject *o, const char *slot)
{
    QString r;
    if (o)
        QMetaObject::invokeMethod(o, slot, Qt::DirectConnection, Q_RETURN_ARG(QString, r));
    return r;
}

QObject *toolOf(const QString &id)
{
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        if (t->id() == id)
            return toolObjectOf(t);
    return nullptr;
}

// speech (a tone) and silence, 16 kHz mono
bool speechWav(const QString &file, int parts)
{
    QVector<float> s;
    for (int p = 0; p < parts; ++p) {
        for (int i = 0; i < 16000 * 2; ++i)
            s << 0.25f * std::sin(2 * float(M_PI) * 220.f * float(s.size()) / 16000.f);
        for (int i = 0; i < 16000; ++i)
            s << 0.0f;
    }
    QByteArray h("RIFF");
    auto u32 = [&h](quint32 v) { char b[4]; qToLittleEndian(v, b); h.append(b, 4); };
    auto u16 = [&h](quint16 v) { char b[2]; qToLittleEndian(v, b); h.append(b, 2); };
    const quint32 data = quint32(s.size()) * 2;
    u32(36 + data);
    h.append("WAVEfmt ");
    u32(16);
    u16(1);
    u16(1);
    u32(16000);
    u32(32000);
    u16(2);
    u16(16);
    h.append("data");
    u32(data);
    QByteArray pcm(int(data), Qt::Uninitialized);
    for (int i = 0; i < s.size(); ++i)
        qToLittleEndian(qint16(s[i] * 32767), pcm.data() + 2 * i);
    return writeText(file, h + pcm);
}

AiModelWindow *shownModelWindow()
{
    AiModelWindow *found = nullptr;
    for (QWidget *t : QApplication::topLevelWidgets())
        if (auto *m = qobject_cast<AiModelWindow *>(t); m && m->isVisible())
            found = m;
    return found;
}

// a package made as tools/make-package.py makes the add-ons: a manifest and the files under payload/
bool makePackage(const QJsonObject &manifest, const QMap<QString, QByteArray> &payload, const QString &out)
{
    const QString stage = ctx().work + QStringLiteral("/stage-") + manifest.value(QStringLiteral("id")).toString();
    QDir(stage).removeRecursively();
    writeText(stage + QStringLiteral("/manifest.json"), QJsonDocument(manifest).toJson());
    for (auto i = payload.begin(); i != payload.end(); ++i)
        writeText(stage + QStringLiteral("/payload/") + i.key(), i.value());
    QDir().mkpath(QFileInfo(out).absolutePath());
#ifdef Q_OS_ANDROID
    // (Android 0.106.0, item 343) a tablet has no Python: the package as make-package.py writes it, by the test's own ZIP writer
    // (cs_zip.cpp, which A-cases and S-A07 use there already)
    const bool made = makeAddonPackage(stage, out);
    QDir(stage).removeRecursively();
    return made && QFileInfo::exists(out);
#endif
    int rc = -1;
    // (Windows 0.106.0, item 304: a Windows package there, as packaging/windows/win-addons.sh makes it, with the runner's Python)
    QStringList args = {QStringLiteral("-I"), ctx().sourceDir + QStringLiteral("/tools/make-package.py"), QStringLiteral("addon")};
    if (plat::isWindows)
        args << QStringLiteral("--platform") << QStringLiteral("windows-x64");
    const QString log = runTool(plat::pythonProgram(), args + QStringList{stage, out}, &rc);
    QDir(stage).removeRecursively();
    if (rc != 0)
        note(QStringLiteral("make-package.py: ") + log.left(400));
    return rc == 0 && QFileInfo::exists(out);
}

// File > Install Update or Add-on with a package: Install, then OK (or Later when a restart is asked for)
void installThroughWindow(MainWindow *w, const QString &file)
{
    clickLater(500, QStringLiteral("Install"));
    clickLater(1500, QStringLiteral("Later"), 10);
    answerBoxLater(1500, QMessageBox::Ok);
    w->installPackage(file);
    settle(1500);
}

// the tree item of a list by its first column
QTreeWidgetItem *itemNamed(QTreeWidget *t, const QString &name)
{
    for (int i = 0; t && i < t->topLevelItemCount(); ++i)
        if (t->topLevelItem(i)->text(0) == name)
            return t->topLevelItem(i);
    return nullptr;
}

// xdotool with the event loop running (the program under test is this process); (Windows 0.106.0, item 304) SendInput there,
// through plat::mouseScript, which takes xdotool's words
bool xdo(const QStringList &args) { return plat::mouseScript(args); }

QStringList commandsOf(MainWindow *w, const QString &prefix)
{
    // the names first: finding a menu place opens menus, and menus filled on opening make their entries anew
    QStringList names, out;
    for (QAction *a : w->findChildren<QAction *>())
        if (a->objectName().startsWith(prefix))
            names << a->objectName();
    names.removeDuplicates();
    for (const QString &n : names)
        if (!menuPathOf(w, n).isEmpty())
            out << n;
    return out;
}

} // namespace

// ================================================================ S-R06 record only, Transcribe without the model, a failure, Cancel
void caseSR06()
{
    speechtest::removeCatalogModel();
    QObject *tool = speechToolObject();
    check(tool != nullptr, QStringLiteral("(Speech Transcription is loaded from the build's tool plugins)"), compile::PluginManager::instance().messages().join(QLatin1String("; ")));
    if (!tool)
        return;
    const QString audio = ctx().work + QStringLiteral("/speech.wav");
    speechWav(audio, 2);
    qputenv("QB_SPEECH_SAMPLE", audio.toUtf8());
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1500, 900);
    if (!w || !w->project())
        return;
    showDoc(w, textItems(w->project()).value(3));
    toolhost::host().runCommand(QStringLiteral("speech-transcription.show"));
    settle(400);
    QWidget *panel = w->findChild<QWidget *>(QStringLiteral("speechPanel"));
    check(panel != nullptr, QStringLiteral("the Transcriptions tab is there"));
    if (!panel)
        return;
    // no live mode anywhere: the menus and the options
    QStringList live;
    for (QAction *a : w->findChildren<QAction *>())
        if (a->objectName().startsWith(QLatin1String("tool:speech-transcription")) && a->text().contains(QLatin1String("live"), Qt::CaseInsensitive))
            live << a->text();
    bool optionsLive = true;
    {
        ScopedWaiter waiter(OptionsDialog::staticMetaObject.className());
        withModal<OptionsDialog>(400, [&](OptionsDialog *d) {
            d->showToolSection(QStringLiteral("speech-transcription"));
            settle(300);
            QString all;
            for (QAbstractButton *b : d->findChildren<QAbstractButton *>())
                all += b->text() + QLatin1Char('\n');
            optionsLive = d->findChild<QWidget *>(QStringLiteral("speechMode")) || d->findChild<QWidget *>(QStringLiteral("speechWriteIntoText"))
                          || all.contains(QLatin1String("Transcribe live")) || all.contains(QLatin1String("as I speak"));
            shot(d, QStringLiteral("r06-options"));
            d->reject();
        }, 100, waiter.alive);
        chooseByMenu(w, QStringLiteral("options"));
        settle(400);
    }
    check(live.isEmpty() && !optionsLive, QStringLiteral("no live transcription in the menus or the options"), live.join(QLatin1String(", ")));
    auto *list = panel->findChild<QListWidget *>(QStringLiteral("speechList"));
    auto transcribeButton = [&]() -> QToolButton * {
        for (int i = 0; list && i < list->count(); ++i)
            if (QWidget *iw = list->itemWidget(list->item(i)))
                if (auto *b = iw->findChild<QToolButton *>(QStringLiteral("speechTranscribeNow")))
                    return b;
        return nullptr;
    };
    auto record = [&]() -> QString {
        bool started = false;
        QMetaObject::invokeMethod(tool, "startRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, audio));
        const QString text = callString(tool, "recordingFile");
        waitFor([tool] { return !callBool(tool, "isBusy"); }, 60000);
        settle(500);
        return started ? text.left(text.size() - 4) + QStringLiteral(".wav") : QString();
    };
    step(QStringLiteral("record without the model"));
    const QString wav1 = record();
    check(!wav1.isEmpty() && QFileInfo::exists(wav1) && callBool(tool, "modelMissing"), QStringLiteral("recording works without the model"),
          wav1 + QStringLiteral(" (") + callString(tool, "lastError") + QLatin1Char(')'));
    QToolButton *tb = transcribeButton();
    check(tb && tb->font().strikeOut() && tb->isEnabled(), QStringLiteral("Transcribe is struck through while the model is missing"));
    shot(w, QStringLiteral("r06-struck-through"));
    if (tb)
        QTest::mouseClick(tb, Qt::LeftButton);
    settle(600);
    AiModelWindow *m = shownModelWindow();
    check(m && m->modelIds().contains(speechtest::catalogModelId()), QStringLiteral("... its click opens the download window with the speech model"));
    if (m) {
        shot(m, QStringLiteral("r06-download-window"));
        m->close();
        settle(200);
    }
    const QString txt1 = wav1.left(wav1.size() - 4) + QStringLiteral(".txt");
    check(!QFileInfo::exists(txt1) && QFileInfo::exists(wav1), QStringLiteral("... and no text is written; the recording stays"));
    step(QStringLiteral("a model that does not load: the transcription fails"));
    speechtest::installCatalogModel("FAIL");
    settle(1800);   // the panel looks at the model now and then
    QString warned;
    {
        ScopedWaiter waiter(QMessageBox::staticMetaObject.className());
        withModal<QMessageBox>(300, [&warned](QMessageBox *b) {
            warned = b->text();
            b->accept();
        }, 40, waiter.alive);
        tb = transcribeButton();
        check(tb && !tb->font().strikeOut(), QStringLiteral("(with a model file Transcribe is not struck through)"));
        if (tb)
            QTest::mouseClick(tb, Qt::LeftButton);
        waitFor([tool] { return !callBool(tool, "isBusy"); }, 30000);
        settle(800);
    }
    const QString status = panel->findChild<QLabel *>(QStringLiteral("speechStatus")) ? panel->findChild<QLabel *>(QStringLiteral("speechStatus"))->text() : QString();
    const QString error = callString(tool, "lastError");
    check(QFileInfo::exists(wav1) && !QFileInfo::exists(txt1) && !QFileInfo::exists(txt1 + QStringLiteral(".part")),
          QStringLiteral("a failed transcription keeps the recording and leaves no text"));
    check(!(error + status + warned).trimmed().isEmpty(), QStringLiteral("... and the writer is told"), QStringLiteral("error '%1' status '%2' box '%3'").arg(error, status, warned));
    shot(w, QStringLiteral("r06-failed"));
    step(QStringLiteral("Cancel"));
    speechtest::installCatalogModel();
    settle(1800);
    speechWav(audio, 8);
    const QString wav2 = record();
    qputenv("QBAI_FAKE_TRANSCRIBE_MS", "1500");
    QElapsedTimer t;
    t.start();
    bool started = false;
    if (!wav2.isEmpty())
        QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, wav2));
    settle(1500);
    auto *cancel = panel->findChild<QPushButton *>(QStringLiteral("speechTranscribeCancel"));
    auto *bar = panel->findChild<QProgressBar *>(QStringLiteral("speechTranscribeProgress"));
    check(started && callBool(tool, "isTranscribingRecording") && cancel && cancel->isVisible() && bar && bar->isVisible(),
          QStringLiteral("a transcription shows its progress and Cancel"));
    shot(w, QStringLiteral("r06-progress"));
    if (cancel)
        QTest::mouseClick(cancel, Qt::LeftButton);
    const bool ended = waitFor([tool] { return !callBool(tool, "isBusy"); }, 20000);
    settle(500);
    const QString txt2 = wav2.left(wav2.size() - 4) + QStringLiteral(".txt");
    check(ended && t.elapsed() < 20000 && QFileInfo::exists(wav2) && !QFileInfo::exists(txt2),
          QStringLiteral("Cancel stops it long before the end; the recording stays, no text that looks complete"), QString::number(t.elapsed()));
    qunsetenv("QBAI_FAKE_TRANSCRIBE_MS");
    step(QStringLiteral("Transcribe again: the text"));
    bool again = false;
    QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, again), Q_ARG(QString, wav1));
    waitFor([tool] { return !callBool(tool, "isBusy"); }, 60000);
    settle(500);
    check(again && readText(txt1).trimmed().size() > 5, QStringLiteral("with a good model Transcribe writes the text of the kept recording"), readText(txt1).left(100));
    finishProject(w);
}

// ================================================================ S-R07 the add-on "Transcription Model"
void caseSR07()
{
    const QString standard = speechtest::installCatalogModel();
    QObject *tool = speechToolObject();
    QObject *addon = toolOf(QStringLiteral("transcription-model"));
    check(tool && addon, QStringLiteral("(Speech Transcription and Transcription Model are loaded from the build's tool plugins)"),
          compile::PluginManager::instance().messages().join(QLatin1String("; ")));
    if (!tool || !addon)
        return;
    const QString audio = ctx().work + QStringLiteral("/speech.wav");
    speechWav(audio, 2);
    qputenv("QB_SPEECH_SAMPLE", audio.toUtf8());
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1500, 900);
    if (!w || !w->project())
        return;
    toolhost::host().runCommand(QStringLiteral("speech-transcription.show"));
    settle(300);
    check(callString(tool, "installedModelFile") == standard, QStringLiteral("before the add-on: the standard model is in use"));
    step(QStringLiteral("File > Install Update or Add-on: Transcription Model"));
    QJsonObject manifest = QJsonDocument::fromJson(readText(ctx().sourceDir + QStringLiteral("/addons/transcription-model/manifest.json")).toUtf8()).object();
    const QString pkg = ctx().work + QStringLiteral("/transcription-model.qbpkg");
    // (the add-on's plug-in is the build's own in tool-plugins, loaded already; the package carries the add-on's folder)
    const bool made = makePackage(manifest, {{QStringLiteral("transcription-model/README.txt"), "The add-on's folder.\n"}}, pkg);
    check(made, QStringLiteral("(the add-on's package is made)"));
    installThroughWindow(w, pkg);
    bool on = false;
    for (const addons::Installed &a : addons::installedAddons())
        on = on || (a.manifest.id == QLatin1String("transcription-model") && a.enabled);
    check(on, QStringLiteral("the add-on is installed and on"));
    step(QStringLiteral("Edit > Writing Tools > Transcription Model: a file of one's own"));
    if (!chooseByMenu(w, QStringLiteral("tool:transcription-model.show")))
        toolhost::host().runCommand(QStringLiteral("transcription-model.show"));
    settle(500);
    QWidget *win = nullptr;
    for (QWidget *t : QApplication::topLevelWidgets())
        if (t->objectName() == QLatin1String("transcriptionModelWindow") && t->isVisible())
            win = t;
    check(win != nullptr, QStringLiteral("the add-on's window opens"));
    if (!win) {
        finishProject(w);
        return;
    }
    auto choose = [&](const QString &file) {
        QMetaObject::invokeMethod(win, "chooseFile", Qt::DirectConnection, Q_ARG(QString, file));
        waitFor([win] { return !callBool(win, "isChecking"); }, 120000);
        settle(300);
        return callString(win, "message");
    };
    const QString junk = ctx().work + QStringLiteral("/notes.bin");
    writeText(junk, QByteArray("this is not a model file at all, only some text\n").repeated(10));
    QString msg = choose(junk);
    check(msg.contains(QLatin1String("not used")) && callString(tool, "installedModelFile") == standard, QStringLiteral("a file that is no model is refused; the standard model stays"), msg);
    const QString crashing = ctx().work + QStringLiteral("/crash.bin");
    writeText(crashing, speechtest::turboHeader() + "CRASH" + QByteArray(4096, 'x'));
    msg = choose(crashing);
    check(msg.contains(QLatin1String("not used")) && callString(tool, "installedModelFile") == standard,
          QStringLiteral("a model file that ends the checking process is refused, and the program goes on"), msg);
    const QString good = ctx().work + QStringLiteral("/my-model.bin");
    // (Windows 0.100.0) the same file can be written with another drive letter case or other separators there
    auto isGood = [&good](const QString &f) {
#ifdef Q_OS_WIN
        return QDir::cleanPath(QDir::fromNativeSeparators(f)).compare(QDir::cleanPath(QDir::fromNativeSeparators(good)), Qt::CaseInsensitive) == 0;
#else
        return f == good;
#endif
    };
    writeText(good, speechtest::turboHeader() + "GOOD" + QByteArray(4096, 'x'));
    msg = choose(good);
    check(msg.contains(QLatin1String("passed")) && isGood(callString(tool, "installedModelFile")), QStringLiteral("a good model passes its test transcription and replaces the standard one"),
          msg + QStringLiteral(" | ") + callString(tool, "installedModelFile") + QStringLiteral(" | ") + good);
    check(callString(win, "inUse").contains(QLatin1String("my-model.bin")), QStringLiteral("... the window says which one is in use"), callString(win, "inUse"));
    shot(win, QStringLiteral("r07-window"));
    win->close();
    settle(200);
    step(QStringLiteral("Help > Add-on Manager: off and on"));
    auto toggle = [&](bool to) {
        bool done = false;
        ScopedWaiter waiter(AddonManagerDialog::staticMetaObject.className());
        withModal<AddonManagerDialog>(400, [&](AddonManagerDialog *d) {
            QTreeWidgetItem *it = nullptr;
            for (QTreeWidget *t : d->findChildren<QTreeWidget *>())
                if (!it)
                    it = itemNamed(t, QStringLiteral("Transcription Model"));
            if (it) {
                it->setCheckState(0, to ? Qt::Checked : Qt::Unchecked);
                done = true;
            }
            settle(200);
            shot(d, to ? QStringLiteral("r07-manager-on") : QStringLiteral("r07-manager-off"));
            d->reject();
        }, 100, waiter.alive);
        answerBoxLater(900, QMessageBox::No);   // (a restart question, when one comes)
        chooseByMenu(w, QStringLiteral("addonManager"));
        settle(1200);
        return done;
    };
    check(toggle(false), QStringLiteral("the add-on is listed in the Add-on Manager"));
    check(callString(tool, "installedModelFile") == standard && !callBool(tool, "modelMissing"), QStringLiteral("switched off: the standard model is used again"),
          callString(tool, "installedModelFile"));
    toggle(true);
    check(isGood(callString(tool, "installedModelFile")), QStringLiteral("switched on again: the own model, no new check"), callString(tool, "installedModelFile"));
    step(QStringLiteral("a recording with the own model"));
    bool started = false;
    QMetaObject::invokeMethod(tool, "startRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, audio));
    const QString txtFile = callString(tool, "recordingFile");
    waitFor([tool] { return !callBool(tool, "isBusy"); }, 60000);
    settle(400);
    const QString wav = txtFile.left(txtFile.size() - 4) + QStringLiteral(".wav");
    bool wrote = false;
    QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, wrote), Q_ARG(QString, wav));
    waitFor([tool] { return !callBool(tool, "isBusy"); }, 60000);
    settle(400);
    check(started && wrote && readText(txtFile).trimmed().size() > 5, QStringLiteral("... writes the text of a recording"), readText(txtFile).left(100));
    finishProject(w);
}

// ================================================================ S-I13 the mind map with the real mouse
void caseSI13()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1500, 950);
    if (!w || !w->project())
        return;
    Project *p = w->project();
    BinderItem *it = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Story Map"));
    MindMapDoc *doc = mindmaps::docFor(p, it->id);
    doc->change(QStringLiteral("notes"), [doc] {
        for (int i = 0; i < 6; ++i) {
            Note n;
            n.id = i + 1;
            n.text = QStringLiteral("Scene %1").arg(i + 1);
            n.pos = QPointF(60 + (i % 3) * 240, 80 + (i / 3) * 200);
            n.width = 150;
            doc->board.notes << n;
        }
    });
    doc->undoStack()->clear();
    if (QAction *si = action(w, QStringLiteral("showInspector")); si && !si->isChecked())
        si->trigger();
    selectItems(w, {it});
    settle(400);
    auto *insp = w->findChild<Inspector *>();
    insp->showTab(Inspector::MindMap);
    settle(500);
    MindMapPanel *panel = insp->mindMapPanel();
    MindMapView *view = panel ? panel->view() : nullptr;
    MindMapScene *sc = view ? view->boardScene() : nullptr;
    check(sc != nullptr, QStringLiteral("the mind map shows in the inspector"));
    if (!sc)
        return;
    w->activateWindow();
    QWidget *vp = view->viewport();
    const QPoint at = vp->rect().center() + QPoint(20, 10);
    const QPoint g = vp->mapToGlobal(at);
    step(QStringLiteral("the wheel"));
    const QPointF under = view->mapToScene(at);
    const double z0 = view->zoom();
    xdo({QStringLiteral("mousemove"), QString::number(g.x()), QString::number(g.y()), QStringLiteral("sleep"), QStringLiteral("0.2"), QStringLiteral("click"), QStringLiteral("4")});
    settle(200);
    const double z1 = view->zoom();
    const QPointF after = view->mapToScene(at);
    check(z1 > z0 * 1.05, QStringLiteral("the wheel zooms in (%1 -> %2)").arg(z0).arg(z1));
    check(std::abs(after.x() - under.x()) < 4 && std::abs(after.y() - under.y()) < 4, QStringLiteral("... around the pointer: the point under it stays"),
          QStringLiteral("%1,%2 -> %3,%4").arg(under.x()).arg(under.y()).arg(after.x()).arg(after.y()));
    xdo({QStringLiteral("click"), QStringLiteral("5")});
    check(view->zoom() < z1, QStringLiteral("the wheel the other way zooms out"));
    for (int i = 0; i < 4; ++i)
        xdo({QStringLiteral("click"), QStringLiteral("4")});
    settle(200);
    step(QStringLiteral("the right button held and moved"));
    QScrollBar *hs = view->horizontalScrollBar(), *vs = view->verticalScrollBar();
    hs->setValue((hs->minimum() + hs->maximum()) / 2);
    vs->setValue((vs->minimum() + vs->maximum()) / 2);
    settle(100);
    const int h0 = hs->value(), v0 = vs->value();
    bool menuInDrag = false;
    {
        ScopedWaiter waiter(QMenu::staticMetaObject.className());
        withModal<QMenu>(150, [&menuInDrag](QMenu *m) {
            menuInDrag = true;
            m->close();
        }, 30, waiter.alive);
        xdo({QStringLiteral("mousemove"), QString::number(g.x()), QString::number(g.y()), QStringLiteral("sleep"), QStringLiteral("0.2"),
             QStringLiteral("mousedown"), QStringLiteral("3"), QStringLiteral("sleep"), QStringLiteral("0.2"),
             QStringLiteral("mousemove"), QString::number(g.x() - 30), QString::number(g.y() - 20), QStringLiteral("sleep"), QStringLiteral("0.15"),
             QStringLiteral("mousemove"), QString::number(g.x() - 60), QString::number(g.y() - 40), QStringLiteral("sleep"), QStringLiteral("0.15"),
             QStringLiteral("mousemove"), QString::number(g.x() - 80), QString::number(g.y() - 50), QStringLiteral("sleep"), QStringLiteral("0.3"),
             QStringLiteral("mouseup"), QStringLiteral("3")});
        settle(600);
    }
    const int dh = hs->value() - h0, dv = vs->value() - v0;
    check(dh > 0 && dv > 0, QStringLiteral("the right button held and moved moves the map (%1, %2)").arg(dh).arg(dv));
    check(std::abs(dh - 80) <= 6 && std::abs(dv - 50) <= 6, QStringLiteral("... by as much as the pointer moved"), QStringLiteral("%1, %2").arg(dh).arg(dv));
    check(!menuInDrag, QStringLiteral("... and no menu opens"));
    step(QStringLiteral("a right click without movement"));
    QStringList entries;
    {
        ScopedWaiter waiter(QMenu::staticMetaObject.className());
        withModal<QMenu>(150, [&entries](QMenu *m) {
            for (QAction *a : m->actions())
                if (!a->isSeparator())
                    entries << a->text().remove(QLatin1Char('&'));
            shot(m, QStringLiteral("i13-menu"));
            m->close();
        }, 40, waiter.alive);
        const QPoint e = vp->mapToGlobal(QPoint(vp->width() - 25, 25));
        xdo({QStringLiteral("mousemove"), QString::number(e.x()), QString::number(e.y()), QStringLiteral("sleep"), QStringLiteral("0.2"), QStringLiteral("click"),
             QStringLiteral("3")});
        settle(800);
    }
    check(!entries.isEmpty(), QStringLiteral("a right click that does not move opens the board's menu"), entries.join(QLatin1String(", ")));
    step(QStringLiteral("the left drag: the selection box"));
    view->setZoom(1.0, QPointF(0, 0), false);
    settle(200);
    sc->selectIds({});
    const NoteItem *one = sc->noteItem(1);
    const QRectF r1 = one ? one->sceneBoundingRect() : QRectF(60, 80, 150, 60);
    view->centerOn(r1.center());   // the note and the room around it on the screen
    settle(200);
    const QPoint a0 = view->mapFromScene(r1.topLeft() - QPointF(20, 20)), a1 = view->mapFromScene(r1.bottomRight() + QPointF(12, 12));
    const bool inside = vp->rect().contains(a0) && vp->rect().contains(a1);
    const bool dragged = realDrag(vp, a0, vp, a1);
    settle(300);
    const QList<int> sel = sc->selectedIds();
    check(inside, QStringLiteral("(both ends of the drag are in view, the start beside the note)"),
          QStringLiteral("%1,%2 to %3,%4 in %5 x %6").arg(a0.x()).arg(a0.y()).arg(a1.x()).arg(a1.y()).arg(vp->width()).arg(vp->height()));
    check(dragged && sel.contains(1) && !sel.contains(6), QStringLiteral("the left drag on an empty place draws the box and selects the note inside"),
          QStringLiteral("%1 selected").arg(sel.size()));
    shot(w, QStringLiteral("i13-selected"));
    check(doc->board.notes.size() == 6, QStringLiteral("nothing on the board was changed by the mouse"));
    finishProject(w);
}

// ================================================================ S-I14 Undo after editing a note, many times
void caseSI14()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1500, 950);
    if (!w || !w->project())
        return;
    Project *p = w->project();
    BinderItem *it = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Idea Board"));
    MindMapDoc *doc = mindmaps::docFor(p, it->id);
    doc->change(QStringLiteral("notes"), [doc] {
        Note n;
        n.id = 1;
        n.text = QStringLiteral("The first idea");
        n.pos = QPointF(40, 40);
        n.width = 140;
        doc->board.notes << n;
    });
    doc->undoStack()->clear();
    if (QAction *si = action(w, QStringLiteral("showInspector")); si && !si->isChecked())
        si->trigger();
    selectItems(w, {it});
    settle(400);
    auto *insp = w->findChild<Inspector *>();
    insp->showTab(Inspector::MindMap);
    settle(500);
    MindMapView *view = insp->mindMapPanel() ? insp->mindMapPanel()->view() : nullptr;
    MindMapScene *sc = view ? view->boardScene() : nullptr;
    check(sc != nullptr, QStringLiteral("the mind map shows in the inspector"));
    if (!sc)
        return;
    const int rounds = sized(ctx().quick ? 20 : 80, 3);
    int made = 0, undone = 0, menuOff = 0;
    QStringList menuOn;   // the rounds in which Edit > Undo was on, and whether a note was in editing then
    QString firstBad;
    QWidget *vp = view->viewport();
    auto keyOn = [view](Qt::Key k, Qt::KeyboardModifiers m = Qt::NoModifier) {
        QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : view, k, m);
        settle(40);
    };
    // S-I06's path: a double click on the board, typing, Escape, Ctrl+A, Ctrl+C, Ctrl+V, then Ctrl+Z on the board until the note is
    // gone again (the paste, the text, the note); each third round asks Edit > Undo while the note is still edited first
    // 0.100.0 (STF2): the spot of each double click is an empty place of the board. The spots' pattern reached the first note
    // in the full profile's round 43 (80 rounds; the quick profile's 20 never did): a double click there edits that note, as it
    // should, so no note was made and "Idea 43" was typed into "The first idea". A spot on a note or on the overview in the
    // corner is replaced by the next one of the pattern.
    auto spotOf = [vp](int k) {
        return QPoint(40 + (k * 37) % qMax(60, vp->width() - 80), vp->height() - 40 - (k * 23) % qMax(40, vp->height() / 2));
    };
    auto emptyAt = [&](const QPoint &at) {
        if (vp->childAt(at))
            return false;
        const QRect around(at - QPoint(10, 10), QSize(21, 21));
        for (const Note &n : doc->board.notes)
            if (const NoteItem *ni = sc->noteItem(n.id); ni && view->mapFromScene(ni->sceneBoundingRect()).boundingRect().intersects(around))
                return false;
        return true;
    };
    int spotsMoved = 0;
    bool spotsEmpty = true;
    for (int i = 0; i < rounds; ++i) {
        const int before = doc->board.notes.size();
        QPoint spot = spotOf(i);
        for (int k = 1; k <= 12 && !emptyAt(spot); ++k)
            spot = spotOf(i + 97 * k);
        spotsMoved += spot != spotOf(i) ? 1 : 0;
        spotsEmpty = spotsEmpty && emptyAt(spot);
        view->setFocus();
        QTest::mouseDClick(vp, Qt::LeftButton, Qt::NoModifier, spot);
        settle(120);
        const bool editing = sc->editingNote() != nullptr && doc->board.notes.size() == before + 1;
        made += editing ? 1 : 0;
        QTest::keyClicks(QApplication::focusWidget() ? QApplication::focusWidget() : view, QStringLiteral("Idea %1").arg(i));
        settle(40);
        if (i % 3 == 2) {
            QAction *undo = action(w, QStringLiteral("undo"));
            menuOff += undo && !undo->isEnabled() ? 1 : 0;
            if (undo && undo->isEnabled())
                menuOn << QStringLiteral("%1 (editing %2)").arg(i).arg(sc->editingNote() != nullptr);
            chooseByMenu(w, QStringLiteral("undo"));   // (off while the note is edited: the menu says so, nothing changes)
            settle(80);
        }
        keyOn(Qt::Key_Escape);
        view->setFocus();
        keyOn(Qt::Key_A, Qt::ControlModifier);
        keyOn(Qt::Key_C, Qt::ControlModifier);
        keyOn(Qt::Key_V, Qt::ControlModifier);
        for (int k = 0; k < 8 && doc->board.notes.size() > before; ++k)
            keyOn(Qt::Key_Z, Qt::ControlModifier);
        settle(60);
        const bool back = doc->board.notes.size() == before && sc->editingNote() == nullptr;
        undone += back ? 1 : 0;
        if ((!editing || !back) && firstBad.isEmpty()) {
            firstBad = QStringLiteral("round %1: made %2, notes %3 -> %4, editing %5").arg(i).arg(editing).arg(before).arg(doc->board.notes.size()).arg(sc->editingNote() != nullptr);
            QWidget *under = vp->childAt(spot);
            firstBad += QStringLiteral("; at %1,%2 of %3 x %4: %5, popup %6, items %7")
                            .arg(spot.x()).arg(spot.y()).arg(vp->width()).arg(vp->height())
                            .arg(under ? QString::fromLatin1(under->metaObject()->className()) + QLatin1Char(' ') + under->objectName() : QStringLiteral("the view"))
                            .arg(QApplication::activePopupWidget() ? QString::fromLatin1(QApplication::activePopupWidget()->metaObject()->className()) : QStringLiteral("none"))
                            .arg(view->items(spot).size());
        }
        while (doc->board.notes.size() > before && doc->undoStack()->canUndo()) {   // (keep the rounds alike)
            doc->undoStack()->undo();
            settle(30);
        }
    }
    shot(w, QStringLiteral("i14-board"));
    fact(QStringLiteral("S-I14 Edit > Undo while a note is edited"), QStringLiteral("off in %1 of %2 rounds%3").arg(menuOff).arg((rounds + 1) / 3)
                                                                .arg(menuOn.isEmpty() ? QString() : QStringLiteral("; on in round ") + menuOn.join(QLatin1String(", "))));
    fact(QStringLiteral("S-I14 spots of the pattern that lay on a note or the overview (another one taken)"), spotsMoved);
    check(spotsEmpty, QStringLiteral("(every double click is on an empty place of the board)"));
    check(made == rounds, QStringLiteral("%1 times a double click on the board makes a note in editing").arg(rounds), firstBad);
    check(undone == rounds, QStringLiteral("... and after Escape, Ctrl+A, C, V, Ctrl+Z takes the paste and the note back: no crash"), firstBad);
    check(sc->editingNote() == nullptr && doc->board.notes.size() == 1 && doc->board.note(1) && doc->board.note(1)->text == QLatin1String("The first idea"),
          QStringLiteral("the board is as before: one note, nothing edited"), QString::number(doc->board.notes.size()));
    // Redo brings the last one back, a further edit, then all is saved
    doc->undoStack()->redo();
    settle(150);
    check(doc->board.notes.size() == 2 && sc->editingNote() == nullptr, QStringLiteral("Redo brings the last note back (not in editing)"));
    w = reopenWindow(w);
    BinderItem *again = w && w->project() ? itemByTitle(w->project(), QStringLiteral("Idea Board")) : nullptr;
    MindMapDoc *d2 = again ? mindmaps::docFor(w->project(), again->id) : nullptr;
    check(d2 && d2->board.notes.size() == 2, QStringLiteral("after closing and opening the board has the two notes"));
    if (w)
        finishProject(w);
}

// ================================================================ U-30 a cut-off message in full
void caseU30()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 820, 700);
    if (!w || !w->project())
        return;
    showDoc(w, textItems(w->project()).value(2));
    const QString longText = QStringLiteral("The backup could not be written to the folder that was chosen in the options, because the drive "
                                            "is not connected; the project itself is saved, and the next backup is tried when you close it. END-MARK");
    auto shownDialog = []() -> FullMessageDialog * {
        FullMessageDialog *d = nullptr;
        for (QWidget *t : QApplication::topLevelWidgets())
            if (auto *f = qobject_cast<FullMessageDialog *>(t); f && f->isVisible())
                d = f;
        return d;
    };
    // 0.103.1 (item 227): the window's notes show in the bottom line's right part (the inspector's foot) while the inspector is
    // shown, else in the editor's footer; the case follows the place (0.105.0, item 246: it looked only in the footer)
    step(QStringLiteral("a long note in the bottom line"));
    w->showStatusNote(longText, 0);
    settle(300);
    MessageLine *line = w->messageLine();
    const bool inBottomLine = line && line->isInline() && line->isVisible();
    FooterStatus *fs = visiblePane(w) ? visiblePane(w)->footerStatus() : nullptr;
    QWidget *where = inBottomLine ? static_cast<QWidget *>(line) : static_cast<QWidget *>(fs);
    const QString place = inBottomLine ? QStringLiteral("the bottom line") : QStringLiteral("the editor's footer");
    if (inBottomLine)
        check(line->shownStanding() == longText && line->isCutOff(), QStringLiteral("%1 holds the note and it is cut off").arg(place),
              line->shownStanding().left(60));
    else
        check(fs && fs->noteText() == longText && fs->cutText() == longText, QStringLiteral("%1 holds the note and it is cut off").arg(place),
              fs ? fs->cutText().left(60) : QString());
    shot(w, QStringLiteral("u30-footer"));
    QString copied, shownText;
    QSize dialogSize;
    if (where) {
        const QPoint c = where->mapToGlobal(where->rect().center());
        QApplication::clipboard()->setText(QStringLiteral("before"));
        xdo({QStringLiteral("mousemove"), QString::number(c.x()), QString::number(c.y()), QStringLiteral("sleep"), QStringLiteral("0.2"), QStringLiteral("click"), QStringLiteral("1")});
        settle(400);
        if (FullMessageDialog *d = shownDialog()) {
            shownText = d->text();
            dialogSize = d->size();
            shot(d, QStringLiteral("u30-full"));
            if (auto *copy = d->findChild<QPushButton *>(QStringLiteral("fullMessageCopy")))
                QTest::mouseClick(copy, Qt::LeftButton);
            settle(150);
            copied = QApplication::clipboard()->text();
            if (auto *close = d->findChild<QPushButton *>(QStringLiteral("fullMessageClose")))
                QTest::mouseClick(close, Qt::LeftButton);
            settle(200);
        }
    }
    check(shownText == longText, QStringLiteral("a click on it opens a window with the whole text (%1)").arg(place), shownText.left(80));
    check(dialogSize.width() <= w->width() * 0.9 + 1 && dialogSize.height() <= w->height() * 0.9 + 1, QStringLiteral("... never larger than 90 % of the window"),
          QStringLiteral("%1 x %2").arg(dialogSize.width()).arg(dialogSize.height()));
    check(copied == longText, QStringLiteral("... Copy puts the whole text on the clipboard"));
    check(shownDialog() == nullptr, QStringLiteral("... Close closes it"));
    w->showStatusNote(QString(), 0);
    step(QStringLiteral("a short note"));
    w->showStatusNote(QStringLiteral("Saved."), 0);
    settle(200);
    if (where)
        QTest::mouseClick(where, Qt::LeftButton);
    settle(300);
    check(shownDialog() == nullptr, QStringLiteral("a short note opens nothing"));
    w->showStatusNote(QString(), 0);
    step(QStringLiteral("a long message in the window's message line"));
    MessageLine *ml = w->messageLine();
    QString lineShown;
    if (ml) {
        QString veryLong;
        for (int i = 0; i < 30; ++i)
            veryLong += QStringLiteral("part%1 of a long message ").arg(i);
        veryLong += QStringLiteral("END-MARK");
        ml->post(veryLong, 60000);
        settle(300);
        check(ml->isVisible() && ml->isCutOff(), QStringLiteral("the window's message line cuts a long message off"));
        QTest::mouseClick(ml, Qt::LeftButton);
        settle(300);
        if (FullMessageDialog *d = shownDialog()) {
            lineShown = d->text();
            d->close();
        }
        check(lineShown == veryLong, QStringLiteral("... a click opens it in full"), lineShown.right(40));
    } else {
        check(false, QStringLiteral("the window has a message line"));
    }
    finishProject(w);
}

// ================================================================ S-A09 a part of the program switched off
void caseSA09()
{
    const QString v = variant();
    if (v.isEmpty()) {
        // the part's package, as the AppImage carries it (the build's Scratch Pad), and one home for the three starts
        const QString parts = ctx().dir + QStringLiteral("/builtin-addons");
        QJsonObject manifest = QJsonDocument::fromJson(readText(ctx().sourceDir + QStringLiteral("/addons/tool-scratch-pad/manifest.json")).toUtf8()).object();
        // (Windows 0.106.0, item 304: qb-scratch-pad.dll there, as packaging/windows/win-addons.sh packs it)
        const QString libName = QLatin1String(plat::isWindows ? "qb-scratch-pad.dll" : "libqb-scratch-pad.so");
        QFile lib(ctx().buildDir + QStringLiteral("/tool-plugins/") + libName);
        if (!lib.open(QIODevice::ReadOnly)) {
            note(QStringLiteral("SKIP  S-A09: the build has no Scratch Pad plug-in (target qb-scratch-pad)"));
            check(!plat::isWindows, QStringLiteral("(Windows: the build has the Scratch Pad plug-in)"), lib.fileName());
            return;
        }
        const bool made = makePackage(manifest, {{QStringLiteral("plugins/") + libName, lib.readAll()}}, parts + QStringLiteral("/tool-scratch-pad.qbpkg"));
        check(made, QStringLiteral("(the part's package is made)"));
        if (!made)
            return;
        const QString home = ctx().dir + QStringLiteral("/home-shared");
        QDir().mkpath(home);
        QMap<QString, QString> env{{QStringLiteral("HOME"), home}, {QStringLiteral("QB_BUILTIN_ADDONS"), parts},
                                   {QStringLiteral("QB_PLUGIN_PATH"), ctx().buildDir + QStringLiteral("/plugins")}};
        // (Windows 0.106.0) one data folder for the three starts there (subCase gives each a fresh one otherwise)
        if (plat::isWindows) {
            QDir().mkpath(home + QStringLiteral("/data"));
            env.insert(QStringLiteral("QB_DATA_DIR"), QDir::toNativeSeparators(home + QStringLiteral("/data")));
        }
        for (const QString &start : {QStringLiteral("first"), QStringLiteral("off"), QStringLiteral("on")}) {
            QString fails;
            const int n = subCase(start, env, &fails);
            check(n == 0, QStringLiteral("the start \"%1\" passes").arg(start), n < 0 ? QStringLiteral("it did not end") : fails);
        }
        return;
    }
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1400, 900);
    if (!w || !w->project())
        return;
    bool installed = false, builtIn = false, enabled = false;
    for (const addons::Installed &a : addons::installedAddons())
        if (a.manifest.id == QLatin1String("tool-scratch-pad")) {
            installed = true;
            builtIn = a.builtIn;
            enabled = a.enabled;
        }
    const QStringList commands = commandsOf(w, QStringLiteral("tool:scratch-pad"));
    auto manager = [&](bool tick, bool *removable) {
        bool found = false;
        QString hint;
        ScopedWaiter waiter(AddonManagerDialog::staticMetaObject.className());
        withModal<AddonManagerDialog>(400, [&](AddonManagerDialog *d) {
            auto *parts = d->findChild<QTreeWidget *>(QStringLiteral("addonParts"));
            QTreeWidgetItem *it = itemNamed(parts, QStringLiteral("Scratch Pad"));
            QPushButton *remove = nullptr;
            for (QPushButton *b : d->findChildren<QPushButton *>())
                if (b->text() == QLatin1String("Remove Add-on"))
                    remove = b;
            if (it) {
                found = true;
                parts->setCurrentItem(it);
                settle(100);
                if (removable)
                    *removable = remove && remove->isEnabled();
                it->setCheckState(0, tick ? Qt::Checked : Qt::Unchecked);
                settle(200);
            }
            for (QLabel *l : d->findChildren<QLabel *>())
                if (l->text().contains(QLatin1String("restart")))
                    hint = l->text();
            shot(d, QStringLiteral("a09-manager-") + variant());
            d->reject();
        }, 100, waiter.alive);
        answerBoxLater(900, QMessageBox::No);   // "Restart now?": later
        chooseByMenu(w, QStringLiteral("addonManager"));
        settle(1200);
        fact(QStringLiteral("S-A09 the manager's hint (%1)").arg(variant()), hint);
        return found;
    };
    auto stateNow = [] {
        for (const addons::Installed &a : addons::installedAddons())
            if (a.manifest.id == QLatin1String("tool-scratch-pad"))
                return a.enabled;
        return false;
    };
    if (v == QLatin1String("first")) {
        check(installed && builtIn && enabled, QStringLiteral("the first start installs the part (built in, on)"));
        check(!commands.isEmpty(), QStringLiteral("its commands are in the menus"), commands.join(QLatin1String(", ")));
        bool removable = true;
        check(manager(false, &removable), QStringLiteral("Help > Add-on Manager lists it among the parts"));
        check(!removable, QStringLiteral("a part cannot be removed (Remove Add-on is off)"));
        check(!stateNow(), QStringLiteral("its tick taken away switches it off"));
    } else if (v == QLatin1String("off")) {
        check(installed && !enabled, QStringLiteral("the next start leaves the part switched off (not installed again)"));
        check(commands.isEmpty(), QStringLiteral("its commands are gone from the menus"), commands.join(QLatin1String(", ")));
        shot(w, QStringLiteral("a09-off"));
        manager(true, nullptr);
        check(stateNow(), QStringLiteral("its tick switches it on again"));
    } else if (v == QLatin1String("on")) {
        check(installed && enabled, QStringLiteral("the third start: the part is on"));
        check(!commands.isEmpty(), QStringLiteral("its commands are back in the menus"), commands.join(QLatin1String(", ")));
    }
    finishProject(w);
}

// ================================================================ S-A10 a spelling dictionary downloaded when its language is chosen
void caseSA10()
{
    const QString release = ctx().work + QStringLiteral("/release");
    const QJsonObject manifest{{QStringLiteral("id"), QStringLiteral("dictionary-fr")}, {QStringLiteral("name"), QStringLiteral("French spelling dictionary")},
                               {QStringLiteral("version"), QStringLiteral("1.0")}, {QStringLiteral("description"), QStringLiteral("A test dictionary.")},
                               {QStringLiteral("author"), QStringLiteral("Test")}, {QStringLiteral("minApp"), QStringLiteral("0.90.0")}};
    const bool made = makePackage(manifest, {{QStringLiteral("dictionaries/fr_FR.dic"), "3\nbonjour\nmaison\nlivre\n"}, {QStringLiteral("dictionaries/fr_FR.aff"), "SET UTF-8\n"}},
                                  release + QStringLiteral("/dictionary-fr.qbpkg"));
    check(made, QStringLiteral("(the dictionary's package is made)"));
    if (!made)
        return;
    QFile pf(release + QStringLiteral("/dictionary-fr.qbpkg"));
    const QByteArray pkg = pf.open(QIODevice::ReadOnly) ? pf.readAll() : QByteArray();
    QTcpServer server;
    int requests = 0;
    QString lastPath;
    server.listen(QHostAddress::LocalHost);
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        while (QTcpSocket *c = server.nextPendingConnection()) {
            QObject::connect(c, &QTcpSocket::readyRead, c, [&, c] {
                const QByteArray req = c->readAll();
                ++requests;
                lastPath = QString::fromLatin1(req.split(' ').value(1));
                // (Android 0.106.0: the tablet asks for its own name of the same file, core/AiCatalog.cpp)
                if (lastPath.endsWith(QLatin1String("/dictionary-fr.qbpkg")) || lastPath.endsWith(QLatin1String("/dictionary-fr-android.qbpkg")))
                    c->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(pkg.size()) + "\r\nConnection: close\r\n\r\n" + pkg);
                else
                    c->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                c->disconnectFromHost();
            });
        }
    });
    qputenv("QB_AI_ENGINE_SOURCE", QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort()).toUtf8());
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1400, 900);
    if (!w || !w->project())
        return;
    check(!dictionaries::installed(QStringLiteral("dictionary-fr")), QStringLiteral("(no French dictionary at the start)"));
    struct Seen {
        bool combo = false, listed = false, backAfterNo = false, chosen = false;
        QString entry, question, after;
        int requestsAfterNo = -1;
    } s;
    step(QStringLiteral("File > Options > Corrections > Spelling: French"));
    {
        ScopedWaiter waiter(OptionsDialog::staticMetaObject.className());
        withModal<OptionsDialog>(400, [&](OptionsDialog *d) {
            d->showSection(OptionsDialog::SCorrections, QStringLiteral("Spelling"));
            settle(300);
            auto *combo = d->findChild<QComboBox *>(QStringLiteral("optSpellLanguage"));
            s.combo = combo != nullptr;
            const int fr = combo ? combo->findData(QStringLiteral("fr_FR")) : -1;
            if (!combo || fr < 0) {
                d->reject();
                return;
            }
            s.entry = combo->itemText(fr);
            s.listed = s.entry.contains(QLatin1String("not downloaded"));
            shot(d, QStringLiteral("a10-spelling"));
            const int before = combo->currentIndex();
            {
                ScopedWaiter ask(QMessageBox::staticMetaObject.className());
                withModal<QMessageBox>(200, [&](QMessageBox *b) {
                    s.question = b->text();
                    b->button(QMessageBox::No)->click();
                }, 60, ask.alive);
                combo->setCurrentIndex(fr);
                emit combo->activated(fr);
                settle(300);
            }
            s.backAfterNo = combo->currentIndex() == before && !dictionaries::installed(QStringLiteral("dictionary-fr"));
            s.requestsAfterNo = requests;
            {
                ScopedWaiter ask(QMessageBox::staticMetaObject.className());
                withModal<QMessageBox>(200, [](QMessageBox *b) { b->button(QMessageBox::Yes)->click(); }, 60, ask.alive);
                combo->setCurrentIndex(fr);
                emit combo->activated(fr);
                waitFor([] { return dictionaries::installed(QStringLiteral("dictionary-fr")); }, 20000);
                settle(300);
            }
            s.chosen = combo->currentData().toString() == QLatin1String("fr_FR");
            s.after = combo->currentText();
            shot(d, QStringLiteral("a10-downloaded"));
            QPushButton *ok = d->findChild<QDialogButtonBox *>() ? d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok) : nullptr;
            if (ok)
                QTest::mouseClick(ok, Qt::LeftButton);
            if (d->isVisible())
                d->accept();
        }, 100, waiter.alive);
        chooseByMenu(w, QStringLiteral("options"));
        settle(600);
    }
    check(s.combo && s.listed, QStringLiteral("the spelling languages list French as not downloaded"), s.entry);
    check(s.question.contains(QLatin1String("French")) && s.question.contains(QLatin1String("Download")), QStringLiteral("choosing it asks before anything is fetched"), s.question);
    check(s.backAfterNo && s.requestsAfterNo == 0, QStringLiteral("No: the choice goes back and nothing is fetched"), QString::number(s.requestsAfterNo));
    // (Android 0.106.0, the Android phase) the tablet asks for its own package of the dictionary (dictionary-<x>-android.qbpkg)
    const QString frFile = plat::isAndroid ? QStringLiteral("/dictionary-fr-android.qbpkg") : QStringLiteral("/dictionary-fr.qbpkg");
    check(dictionaries::installed(QStringLiteral("dictionary-fr")) && requests == 1 && lastPath.endsWith(frFile) && s.chosen,
          QStringLiteral("Yes: downloaded from the server, installed, French stays chosen"), QStringLiteral("%1 request(s), %2, %3").arg(requests).arg(lastPath, s.after));
    bool listedPart = false, removable = false, removed = false;
    step(QStringLiteral("Help > Add-on Manager: Remove"));
    {
        ScopedWaiter waiter(AddonManagerDialog::staticMetaObject.className());
        withModal<AddonManagerDialog>(400, [&](AddonManagerDialog *d) {
            auto *parts = d->findChild<QTreeWidget *>(QStringLiteral("addonParts"));
            QTreeWidgetItem *it = itemNamed(parts, QStringLiteral("French spelling dictionary"));
            listedPart = it != nullptr;
            QPushButton *remove = nullptr;
            for (QPushButton *b : d->findChildren<QPushButton *>())
                if (b->text() == QLatin1String("Remove Add-on"))
                    remove = b;
            if (it) {
                parts->setCurrentItem(it);
                settle(100);
                removable = remove && remove->isEnabled();
                shot(d, QStringLiteral("a10-manager"));
                ScopedWaiter ask(QMessageBox::staticMetaObject.className());
                withModal<QMessageBox>(200, [](QMessageBox *b) {
                    if (QAbstractButton *yes = b->button(QMessageBox::Yes))
                        yes->click();
                    else
                        b->accept();
                }, 60, ask.alive);
                if (remove)
                    QTest::mouseClick(remove, Qt::LeftButton);
                settle(300);
                removed = !itemNamed(parts, QStringLiteral("French spelling dictionary"));
            }
            d->reject();
        }, 100, waiter.alive);
        chooseByMenu(w, QStringLiteral("addonManager"));   // (a dictionary needs no restart: no question after the window)
        settle(1200);
    }
    check(listedPart && removable, QStringLiteral("the downloaded dictionary is listed with the parts, and it can be removed"));
    check(removed && !dictionaries::installed(QStringLiteral("dictionary-fr")), QStringLiteral("Remove Add-on and Yes: it is gone"));
    qunsetenv("QB_AI_ENGINE_SOURCE");
    finishProject(w);
}

// ================================================================ U-31 toolbars at the window's edges (0.105.0, item 249)
// A toolbar goes to the left edge by its right-click menu and another to the right edge by its grip; both stand upright and
// keep their places when the project is opened again; Reset Toolbar Places brings them back to the top.
void caseU31()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1500, 950);
    if (!w || !w->project())
        return;
    chooseByMenu(w, QStringLiteral("resetToolbarPlaces"));
    settle(300);
    auto barNamed = [&w](toolbars::Bar b) { return w ? w->findChild<GripBar *>(toolbars::barObjectName(b)) : nullptr; };
    GripBar *main = barNamed(toolbars::Bar::Main);
    GripBar *search = barNamed(toolbars::Bar::Search);
    if (!main || !search || !main->isVisible() || !search->isVisible()) {
        check(false, QStringLiteral("the Main and Search toolbars are shown"));
        finishProject(w);
        return;
    }
    check(w->toolBarArea(main) == Qt::TopToolBarArea && w->toolBarArea(search) == Qt::TopToolBarArea, QStringLiteral("(at first both stand at the top)"));
    auto upright = [&w](GripBar *b) {
        const QRect c = w->centralWidget()->geometry();
        return b->orientation() == Qt::Vertical && b->height() > b->width() && b->mapTo(w, QPoint()).y() >= c.top() - 2;
    };
    // (0.106.0, item 254: the window's edges are side bars of the program's own, beside the panes)
    auto atEdge = [&w](GripBar *b, int edge) {
        auto *side = b ? qobject_cast<SideBar *>(b->parentWidget()) : nullptr;
        return side && side->edge() == edge && w->barDock() && w->barDock()->edgeOf(b->objectName()) == edge;
    };
    auto panesLeft = [&w] { return w->paneSplitter()->mapTo(w, QPoint()).x(); };
    auto panesRight = [&w] { return w->paneSplitter()->mapTo(w, QPoint(w->paneSplitter()->width(), 0)).x(); };
    step(QStringLiteral("right-click > Place This Toolbar > At the Left Edge"));
    QStringList entries;
    const QPoint inside(main->gripRect().right() + 6, main->height() / 2);
    check(rightClickChooseOn(main, inside, QStringLiteral("Place This Toolbar > At the Left Edge"), &entries),
          QStringLiteral("the toolbar's right-click menu has Place This Toolbar > At the Left Edge"), entries.join(QLatin1String(", ")));
    settle(400);
    check(atEdge(main, barplaces::Left) && upright(main) && main->mapTo(w, QPoint(main->width(), 0)).x() <= panesLeft() + 1,
          QStringLiteral("the Main toolbar stands upright at the window's left edge, beside the panes"));
    int hidden = 0;
    for (QAction *a : main->actions())
        if (QWidget *b = main->widgetForAction(a); b && !a->isSeparator() && a->isVisible() && !b->isVisible())
            ++hidden;
    check(hidden == 0, QStringLiteral("... with all its buttons in sight"), QString::number(hidden));
    shot(w, QStringLiteral("u31-left"));
    step(QStringLiteral("the Search toolbar by its grip to the right edge"));
    const QRect c = w->centralWidget()->geometry();
    const QPoint from = search->gripRect().center();
    const QPoint to = search->mapFrom(w, QPoint(c.right() - 4, c.center().y())); // (0.106.0: the strip at the very edge)
    QTest::mousePress(search, Qt::LeftButton, Qt::NoModifier, from);
    for (int i = 1; i <= 12; ++i) {
        QTest::mouseMove(search, from + (to - from) * i / 12);
        settle(30);
    }
    shot(w, QStringLiteral("u31-dragging"));
    QTest::mouseRelease(search, Qt::LeftButton, Qt::NoModifier, search->mapFrom(w, QPoint(c.right() - 4, c.center().y())));
    settle(500);
    check(atEdge(search, barplaces::Right) && upright(search) && search->mapTo(w, QPoint()).x() >= panesRight() - 1,
          QStringLiteral("the Search toolbar stands upright at the right edge"));
    shot(w, QStringLiteral("u31-both"));
    step(QStringLiteral("the project closed and opened again"));
    w = reopenWindow(w);
    if (!w)
        return;
    settle(500);
    main = barNamed(toolbars::Bar::Main);
    search = barNamed(toolbars::Bar::Search);
    check(main && search && atEdge(main, barplaces::Left) && atEdge(search, barplaces::Right) && upright(main) && upright(search),
          QStringLiteral("both toolbars are where they were put"));
    QStringList mine = QSettings().value(BarDock::computerKey()).toStringList();
    check(mine.join(QLatin1Char(' ')).contains(QLatin1String("left|")) && mine.join(QLatin1Char(' ')).contains(QLatin1String("right|")),
          QStringLiteral("... kept for this computer"), mine.join(QLatin1String(" / ")));
    step(QStringLiteral("View > Toolbars > Reset Toolbar Places"));
    check(chooseByMenu(w, QStringLiteral("resetToolbarPlaces")), QStringLiteral("Reset Toolbar Places is chosen by mouse"));
    settle(400);
    check(main && search && w->toolBarArea(main) == Qt::TopToolBarArea && w->toolBarArea(search) == Qt::TopToolBarArea
              && main->parentWidget() == w && search->parentWidget() == w
              && main->orientation() == Qt::Horizontal && search->orientation() == Qt::Horizontal,
          QStringLiteral("both are back at the top, lying"));
    finishProject(w);
}

} // namespace cs
