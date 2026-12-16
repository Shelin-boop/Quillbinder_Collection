// The system test, stage 1: the functions of 0.64. S-Y01 to S-Y03: a project in a folder that a
// sync program keeps the same on two computers; S-R05: Record only, transcribed later. Use cases
// that chain the functions as a writer meets them; the single functions are checked in
// qb_v064_tests and qb_v061_tests.
#include "cs.h"
#include "../speech_test_model.h"
#include "ui/AiDownloads.h"
#include "ui/SearchTools.h"
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "compile/PluginManager.h"
#include "core/Addons.h"
#include "core/Snapshots.h"
#include "core/SyncSafety.h"
#include "import/ScrivenerFormat.h"
#include "tools/ToolApi.h"
#include "ui/MainWindow.h"
#include "ui/TextEditor.h"
#include "ui/ToolHost.h"

#include <QAbstractButton>
#include <QDir>
#include <QLineEdit>
#include <QElapsedTimer>
#include <QDialog>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QTest>
#include <QTextDocument>
#include <QUuid>
#include <cstdio>
#ifndef Q_OS_WIN
#include <fcntl.h>
#include <unistd.h>
#endif
#include <QtEndian>

#include <cmath>
#include <random>

namespace cs {

namespace {

QMessageBox *visibleBox(const QString &name)
{
    // (a notice that must not take the keys is a part inside the main window on Android: every widget is looked at)
    for (QWidget *tl : QApplication::allWidgets())
        if (auto *b = qobject_cast<QMessageBox *>(tl))
            if (b->isVisible() && b->objectName() == name)
                return b;
    return nullptr;
}

QMessageBox *waitBox(const QString &name, int ms = 3000)
{
    QMessageBox *b = nullptr;
    waitFor([&] { return (b = visibleBox(name)) != nullptr; }, ms);
    return b;
}

// closes a notice with its default button (as Enter does)
void dismiss(QMessageBox *b)
{
    if (!b)
        return;
    if (QAbstractButton *d = b->defaultButton())
        d->click();
    else
        b->accept();
    settle(150);
}

// a lock as another computer writes it (the format of 0.64)
void foreignLock(const QString &file, const QString &device, const QDateTime &alive)
{
    const QString s = device + QLatin1String(" 4242\ndevice=") + device + QLatin1String("\nuser=ann\ninstance=")
                      + QUuid::createUuid().toString(QUuid::WithoutBraces) + QLatin1String("\nprogram=Quillbinder 0.64.0\nopened=")
                      + alive.addSecs(-3600).toUTC().toString(Qt::ISODate) + QLatin1String("\nalive=")
                      + alive.toUTC().toString(Qt::ISODate) + QLatin1Char('\n');
    writeText(file, s.toUtf8());
}

struct LockAnswer {
    bool asked = false;
    QString name, text, defaultButton;
};

// opens the project and answers the lock question: "cancel" (Escape), "anyway" (the Open
// button), "enter" (the default button). The question of a first opening of a .scriv is answered
// by setUpProgram's timer; this one waits for a box whose name starts with "lock".
LockAnswer openWithAnswer(MainWindow *w, const QString &path, const QString &answer, bool *opened)
{
    auto a = std::make_shared<LockAnswer>();
    auto tries = std::make_shared<int>(0);
    auto look = std::make_shared<std::function<void()>>();
    *look = [a, answer, tries, look] {
        for (QWidget *tl : QApplication::topLevelWidgets())
            if (auto *b = qobject_cast<QMessageBox *>(tl); b && b->isVisible() && b->objectName().startsWith(QLatin1String("lock"))) {
                a->asked = true;
                a->name = b->objectName();
                a->text = b->text();
                a->defaultButton = b->defaultButton() ? b->defaultButton()->text().remove(QLatin1Char('&')) : QString();
                shot(b, QStringLiteral("lock-") + b->objectName() + QLatin1Char('-') + answer);
                if (answer == QLatin1String("enter"))
                    QTest::keyClick(b, Qt::Key_Return);
                else if (answer == QLatin1String("cancel"))
                    QTest::keyClick(b, Qt::Key_Escape);
                else if (auto *open = b->findChild<QPushButton *>(QStringLiteral("lockOpen")))
                    open->click();
                return;
            }
        if (++*tries < 60)
            QTimer::singleShot(150, qApp, *look);
        else
            note(QStringLiteral("(no lock question came)"));
    };
    QTimer::singleShot(300, qApp, *look);
    const bool scriv = path.endsWith(QLatin1String(".scriv"));
    *opened = scriv ? w->openScrivenerProject(path) : w->openProject(path);
    settle(600);
    *tries = 1000;   // stops a look still waiting (nothing was asked)
    return *a;
}

void typeAtEnd(MainWindow *w, const QString &title, const QString &text)
{
    if (TextEditor *e = showDoc(w, itemByTitle(w->project(), title))) {
        e->setFocus();
        QTextCursor c(e->document());
        c.movePosition(QTextCursor::End);
        e->setTextCursor(c);
        keysInto(e, text);
    }
}

MainWindow *bareWindow()
{
    auto *w = new MainWindow;
    w->resize(1400, 950);
    w->show();
    w->activateWindow();
    (void)QTest::qWaitForWindowActive(w, 3000);
    return w;
}

QStringList otherVersions(Project *p, const QString &id)
{
    QStringList out;
    for (const Snapshot &s : snapshots::list(p, id))
        if (s.title.startsWith(QLatin1String("Other version"))) {
            QTextDocument d;
            snapshots::load(p, s, &d);
            out << d.toPlainText();
        }
    return out;
}

} // namespace

// ================================================================ S-Y01 two computers, one project
void caseSY01()
{
    qunsetenv("QB_NO_DIALOGS");   // the questions and notices of the lock are the point here
    for (const QString &fixture : {QStringLiteral("fx1-qb"), QStringLiteral("fx1-scriv")}) {
        const bool scriv = fixture.endsWith(QLatin1String("scriv"));
        const QString path = fixtureCopy(fixture);
        const QString lock = scriv ? path + QStringLiteral("/quillbinder.lock")
                                   : QFileInfo(path).absolutePath() + QStringLiteral("/settings/lock");
        MainWindow *w = bareWindow();
        bool opened = false;
        step(QStringLiteral("%1: the laptop has the project open (its lock renewed a minute ago)").arg(fixture));
        foreignLock(lock, QStringLiteral("laptop"), QDateTime::currentDateTimeUtc().addSecs(-60));
        LockAnswer a = openWithAnswer(w, path, QStringLiteral("cancel"), &opened);
        check(a.asked && a.name == QLatin1String("lockOtherDevice") && a.text.contains(QLatin1String("laptop")) && !opened && !w->project(),
              QStringLiteral("%1: opening asks first and names the other computer; Cancel leaves the project closed").arg(fixture),
              a.name + QStringLiteral(": ") + a.text);
        check(syncsafe::readLock(lock).device == QLatin1String("laptop"), QStringLiteral("%1: ... and the laptop's lock stays").arg(fixture));
        a = openWithAnswer(w, path, QStringLiteral("anyway"), &opened);
        check(opened && w->project() && syncsafe::readLock(lock).instance == syncsafe::instanceId(),
              QStringLiteral("%1: Open Anyway opens it, and the lock names this computer now").arg(fixture));
        if (!w->project()) {
            dropWindow(w);
            continue;
        }
        typeAtEnd(w, QStringLiteral("Scene 3"), QStringLiteral(" Written on this computer."));
        step(QStringLiteral("%1: the laptop opens it again while it is open here").arg(fixture));
        foreignLock(lock, QStringLiteral("laptop"), QDateTime::currentDateTimeUtc());
        QString err;
        w->project()->save(&err);
        QMessageBox *taken = waitBox(QStringLiteral("lockTakenNotice"));
        check(taken && taken->text().contains(QLatin1String("laptop")),
              QStringLiteral("%1: a notice says that the project was opened on the laptop while it is open here").arg(fixture),
              taken ? taken->text() : QString());
        if (taken) {
            shot(taken, QStringLiteral("lock-taken-") + fixture);
            fact(QStringLiteral("S-Y01 %1 default button of the notice").arg(fixture),
                 taken->defaultButton() ? taken->defaultButton()->text() : QString());
            dismiss(taken);   // Keep Working
        }
        typeAtEnd(w, QStringLiteral("Scene 3"), QStringLiteral(" And more."));
        w->project()->save(&err);
        settle(300);
        check(syncsafe::readLock(lock).device == QLatin1String("laptop") && !visibleBox(QStringLiteral("lockTakenNotice")),
              QStringLiteral("%1: Keep Working: this computer no longer renews its lock over the laptop's, and does not ask again").arg(fixture));
        const QString openPath = scriv ? w->project()->scrivenerPath : w->project()->indexPath();
        w->closeProject();
        settle(400);
        check(syncsafe::readLock(lock).device == QLatin1String("laptop"),
              QStringLiteral("%1: closing removes only this computer's own lock").arg(fixture));
        step(QStringLiteral("%1: a lock left over for an hour (the laptop was switched off)").arg(fixture));
        foreignLock(lock, QStringLiteral("laptop"), QDateTime::currentDateTimeUtc().addSecs(-3600));
        a = openWithAnswer(w, openPath, QStringLiteral("enter"), &opened);
        check(a.asked && a.name == QLatin1String("lockLeftOver") && opened && w->project(),
              QStringLiteral("%1: a lock not renewed for an hour counts as left over: Enter (Open is the default) opens").arg(fixture),
              a.name + QStringLiteral(", default: ") + a.defaultButton);
        if (w->project()) {
            BinderItem *it = itemByTitle(w->project(), QStringLiteral("Scene 3"));
            check(it && w->project()->docs()->plainText(it->id).contains(QLatin1String("Written on this computer. And more.")),
                  QStringLiteral("%1: what was written while the laptop held the lock is there").arg(fixture));
        }
        if (!scriv) {
            finishProject(w);
            check(!QFileInfo::exists(lock), QStringLiteral("%1: closing leaves no lock").arg(fixture));
        } else {
            w->closeProject();
            settle(300);
            check(!QFileInfo::exists(lock), QStringLiteral("%1: closing leaves no lock in the .scriv").arg(fixture));
        }
        checkCleanWindows(w);
        dropWindow(w);
        settle(300);
    }
}

// ================================================================ S-Y02 changed elsewhere and here
void caseSY02()
{
    qunsetenv("QB_NO_DIALOGS");   // the conflict notice is part of the case
    QString err;
    // ---- Scrivener format: the sync program writes a content.rtf while the same text is edited here
    {
        const QString scrivPath = fixtureCopy(QStringLiteral("fx1-scriv"));
        MainWindow *w = openWindow(scrivPath);
        if (Project *p = w->project()) {
            step(QStringLiteral("Scrivener format: a text changed here and in the .scriv"));
            BinderItem *it = itemByTitle(p, QStringLiteral("Scene 6"));
            typeAtEnd(w, QStringLiteral("Scene 6"), QStringLiteral(" Written here in Scrivener format."));
            p->save(&err);
            settle(300);
            QString uuid;
            {
                const QString x = readText(scrivener::scrivxIn(p->scrivenerPath));
                const int t = int(x.indexOf(QLatin1String("<Title>Scene 6</Title>")));
                const int u = t > 0 ? int(x.lastIndexOf(QLatin1String("UUID=\""), t)) : -1;
                if (u > 0)
                    uuid = x.mid(u + 6, 36);
            }
            const QString rtf = p->scrivenerPath + QStringLiteral("/Files/Data/") + uuid + QStringLiteral("/content.rtf");
            if (it && QFileInfo::exists(rtf)) {
                QTest::qWait(1100);
                writeText(rtf, "{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0 Times;}}\\f0 The laptop wrote this version of scene six.\\par}");
                typeAtEnd(w, QStringLiteral("Scene 6"), QStringLiteral(" Second change here."));
                p->save(&err);
                settle(500);
                const QStringList others = otherVersions(p, it->id);
                check(others.join(QLatin1Char('|')).contains(QLatin1String("laptop wrote")) && readText(rtf).contains(QLatin1String("Second change here")),
                      QStringLiteral("Scrivener format: the laptop's version becomes a snapshot, this computer's text is written; nothing is lost"),
                      readText(rtf).left(300));
                dismiss(waitBox(QStringLiteral("conflictNotice"), 1500));
            } else {
                check(false, QStringLiteral("(the scene's content.rtf in the .scriv)"), rtf);
            }
            w->closeProject();
            settle(300);
        }
        checkCleanWindows(w);
        dropWindow(w);
        settle(300);
    }
    // ---- Quillbinder format
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    Project *p = w->project();
    if (!p)
        return;
    const QString conflicts = p->settingsDir() + QStringLiteral("/conflicts");
    step(QStringLiteral("a text changed here and by the sync program, twice, while the writer types"));
    BinderItem *it = itemByTitle(p, QStringLiteral("Scene 2"));
    TextEditor *e = showDoc(w, it);
    if (!e || !it)
        return;
    const QString path = p->docs()->textPath(it->id);
    e->setFocus();
    {
        QTextCursor c(e->document());
        c.movePosition(QTextCursor::End);
        e->setTextCursor(c);
    }
    keysInto(e, QStringLiteral(" The first part typed here."));
    p->save(&err);
    QTest::qWait(1100);
    writeText(path, "The laptop's first version of scene two.\n");
    keysInto(e, QStringLiteral(" More typed here."));
    p->save(&err);
    settle(400);
    QMessageBox *n = waitBox(QStringLiteral("conflictNotice"), 1500);
    check(n && n->text().contains(QLatin1String("Scene 2")), QStringLiteral("the notice names the document and where the other version is"),
          n ? n->text() : QString());
    if (n) {
        shot(n, QStringLiteral("conflict-notice"));
        dismiss(n);
    }
    QTest::qWait(1100);
    writeText(path, "The laptop's second version of scene two.\n");
    e->setFocus();
    keysInto(e, QStringLiteral(" The last words typed here."));
    p->save(&err);
    settle(400);
    dismiss(waitBox(QStringLiteral("conflictNotice"), 1500));
    const QStringList others = otherVersions(p, it->id);
    const QStringList copies = QDir(conflicts).entryList(QDir::Files);
    QString copiesText;
    for (const QString &c : copies)
        copiesText += readText(conflicts + QLatin1Char('/') + c);
    const QString onDisk = readText(path);
    check(onDisk.contains(QLatin1String("The first part typed here.")) && onDisk.contains(QLatin1String("More typed here."))
              && onDisk.contains(QLatin1String("The last words typed here.")),
          QStringLiteral("the text typed here is saved whole"), onDisk.right(200));
    check(others.join(QLatin1Char('|')).contains(QLatin1String("first version")) && others.join(QLatin1Char('|')).contains(QLatin1String("second version"))
              && copiesText.contains(QLatin1String("first version")) && copiesText.contains(QLatin1String("second version")),
          QStringLiteral("both versions of the laptop are kept, as snapshots and as copies in settings/conflicts"),
          QStringLiteral("%1 snapshots; copies: %2").arg(others.size()).arg(copies.join(QLatin1String(", "))));
    // the project file changed elsewhere while the binder changes here
    step(QStringLiteral("the project file changed by the sync program while the binder changes here"));
    QTest::qWait(1100);
    {
        QString qbx = readText(p->indexPath());
        qbx.replace(QLatin1String(">Scene 9<"), QLatin1String(">Scene 9 renamed on the laptop<"));
        qbx.replace(QLatin1String("\"Scene 9\""), QLatin1String("\"Scene 9 renamed on the laptop\""));
        writeText(p->indexPath(), qbx.toUtf8());
    }
    if (BinderItem *s5 = itemByTitle(p, QStringLiteral("Scene 5"))) {
        s5->title = QStringLiteral("Scene 5 renamed here");
        p->notifyItemChanged(s5);
    }
    p->save(&err);
    settle(400);
    dismiss(waitBox(QStringLiteral("conflictNotice"), 1500));
    {
        const QStringList kept = QDir(conflicts).entryList({QStringLiteral("project file*"), QStringLiteral("*.qbx")}, QDir::Files);   // an encrypted project names the copy after the file
        check(!kept.isEmpty() && readText(conflicts + QLatin1Char('/') + kept.value(0)).contains(QLatin1String("renamed on the laptop"))
                  && readText(p->indexPath()).contains(QLatin1String("Scene 5 renamed here")),
              QStringLiteral("the project file: this computer's binder is saved, the laptop's version is kept as a copy"),
              kept.join(QLatin1String(", ")));
    }
    // a text changed only elsewhere is not overwritten here
    step(QStringLiteral("a text changed only by the sync program, shown here but not edited"));
    BinderItem *s4 = itemByTitle(p, QStringLiteral("Scene 4"));
    showDoc(w, s4);
    settle(300);
    const QString p4 = s4 ? p->docs()->textPath(s4->id) : QString();
    QTest::qWait(1100);
    writeText(p4, "Only the laptop changed scene four.\n");
    const QByteArray rawLaptop = [&] { QFile rf(p4); return rf.open(QIODevice::ReadOnly) ? rf.readAll() : QByteArray(); }();
    typeAtEnd(w, QStringLiteral("Scene 7"), QStringLiteral(" Something else typed."));
    p->save(&err);
    settle(300);
    const QString openPath = p->indexPath();
    w->closeProject();
    settle(300);
    const QByteArray rawNow = [&] { QFile rf(p4); return rf.open(QIODevice::ReadOnly) ? rf.readAll() : QByteArray(); }();
    check(rawNow == rawLaptop,   // the bytes the laptop wrote (encrypted in an encrypted project, which cannot be read once closed)
          QStringLiteral("a text changed only on the laptop is not overwritten here, not even at closing"), QString::fromUtf8(rawNow.left(120)));
    w->openProject(openPath);
    settle(500);
    if (w->project()) {
        BinderItem *again = itemByTitle(w->project(), QStringLiteral("Scene 4"));
        check(again && w->project()->docs()->plainText(again->id).contains(QLatin1String("Only the laptop changed")),
              QStringLiteral("... opened again, the laptop's text is shown"));
        finishProject(w);
    }
    checkCleanWindows(w);
    dropWindow(w);
}

// ================================================================ S-Y03 texts that have not arrived yet
void caseSY03()
{
    qunsetenv("QB_NO_DIALOGS");   // the notice after opening is part of the case
    const QString path = fixtureCopy(QStringLiteral("fx1-qb"));
    const QStringList titles = {QStringLiteral("Scene 30"), QStringLiteral("Scene 31"), QStringLiteral("Scene 32")};
    QStringList missing;
    QHash<QString, int> counts;
    {
        auto p = Project::open(path, nullptr);
        check(p != nullptr, QStringLiteral("(the project opens to find its files)"));
        if (!p)
            return;
        for (const QString &t : titles)
            if (BinderItem *it = itemByTitle(p.get(), t)) {
                missing << p->docs()->textPath(it->id);
                counts.insert(t, it->charCount);
            }
    }
    const QString held = ctx().work + QStringLiteral("/not-arrived");
    for (int i = 0; i < missing.size(); ++i) {
        copyTree(missing.at(i), held + QStringLiteral("/%1").arg(i));
        QFile::remove(missing.at(i));
    }
    check(missing.size() == 3, QStringLiteral("(three text files taken away)"));
    step(QStringLiteral("the project file has arrived, three of its texts not yet"));
    MainWindow *w = bareWindow();
    w->openProject(path);
    QMessageBox *n = waitBox(QStringLiteral("notArrivedNotice"), 4000);
    check(n && n->text().contains(QLatin1String("Scene 30")) && n->text().contains(QLatin1String("Scene 32")),
          QStringLiteral("a notice after opening names the texts that have not arrived"), n ? n->text() : QString());
    if (n) {
        shot(n, QStringLiteral("not-arrived"));
        dismiss(n);
    }
    Project *p = w->project();
    if (!p) {
        dropWindow(w);
        return;
    }
    if (TextEditor *e = showDoc(w, itemByTitle(p, QStringLiteral("Scene 30")))) {
        e->setFocus();
        keysInto(e, QStringLiteral("Typed into a text that has not arrived."));
        settle(200);
        check(e->isReadOnly() && !e->document()->toPlainText().contains(QLatin1String("Typed into")),
              QStringLiteral("such a text is shown read-only: typing does not change it"));
    }
    typeAtEnd(w, QStringLiteral("Scene 2"), QStringLiteral(" Work goes on while the sync program is busy."));
    QString err;
    p->save(&err);
    const QString openPath = p->indexPath();
    w->closeProject();
    settle(400);
    QStringList written;
    for (const QString &f : missing)
        if (QFileInfo::exists(f))
            written << QFileInfo(f).fileName();
    check(written.isEmpty(), QStringLiteral("saving and closing never write a text that has not arrived (no empty file over it)"),
          written.join(QLatin1String(", ")));
    {
        auto again = Project::open(openPath, nullptr);
        QStringList lost;
        for (const QString &t : titles) {
            BinderItem *it = again ? itemByTitle(again.get(), t) : nullptr;
            if (!it || it->charCount < counts.value(t))
                lost << t;
        }
        check(again && lost.isEmpty(), QStringLiteral("the project file keeps their counts (they are not counted as empty)"),
              lost.join(QLatin1String(", ")));
    }
    step(QStringLiteral("the files arrive"));
    for (int i = 0; i < missing.size(); ++i)
        copyTree(held + QStringLiteral("/%1").arg(i), missing.at(i));
    w->openProject(openPath);
    settle(600);
    check(!waitBox(QStringLiteral("notArrivedNotice"), 1200), QStringLiteral("once they are there: no notice"));
    p = w->project();
    if (p) {
        BinderItem *t30 = itemByTitle(p, QStringLiteral("Scene 30"));
        TextEditor *e2 = showDoc(w, t30);
        check(e2 && !e2->isReadOnly() && t30 && p->docs()->plainText(t30->id).size() > 1000,
              QStringLiteral("the arrived text is shown and can be edited"));
        if (e2) {
            e2->setFocus();
            QTextCursor c(e2->document());
            c.movePosition(QTextCursor::End);
            e2->setTextCursor(c);
            keysInto(e2, QStringLiteral(" Edited after it arrived."));
        }
        finishProject(w);
    }
    checkCleanWindows(w);
    dropWindow(w);
}

// ================================================================ S-R05 Record only, transcribed later
namespace {
QObject *speechObject()
{
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        if (t->id() == QLatin1String("speech-transcription"))
            return toolObjectOf(t);
    return nullptr;
}
bool boolOf(QObject *o, const char *slot)
{
    bool r = false;
    QMetaObject::invokeMethod(o, slot, Qt::DirectConnection, Q_RETURN_ARG(bool, r));
    return r;
}
QString stringOf(QObject *o, const char *slot)
{
    QString r;
    QMetaObject::invokeMethod(o, slot, Qt::DirectConnection, Q_RETURN_ARG(QString, r));
    return r;
}
// 16 kHz mono 16 bit: noise with a tone for speech, very quiet noise for pauses
void writeSpeechWav(const QString &file, int seconds)
{
    std::mt19937 r(11);
    std::uniform_real_distribution<float> u(-1.f, 1.f);
    QByteArray pcm;
    int ms = 0, k = 0;
    while (ms < seconds * 1000) {
        const int speak = 1200 + (k % 3) * 300, pause = (k % 4 == 3) ? 3500 : 1000;
        for (int i = 0; i < (speak + pause) * 16; ++i) {
            const float v = i < speak * 16 ? 0.35f * u(r) + 0.3f * std::sin(2 * float(M_PI) * 220.f * float(i) / 16000.f)
                                           : 0.002f * u(r);
            char b[2];
            qToLittleEndian(qint16(qBound(-32767, int(v * 32767), 32767)), b);
            pcm.append(b, 2);
        }
        ms += speak + pause;
        ++k;
    }
    QByteArray h = "RIFF";
    auto u32 = [&h](quint32 v) {
        char b[4];
        qToLittleEndian(v, b);
        h.append(b, 4);
    };
    auto u16 = [&h](quint16 v) {
        char b[2];
        qToLittleEndian(v, b);
        h.append(b, 2);
    };
    u32(quint32(36 + pcm.size()));
    h += "WAVEfmt ";
    u32(16);
    u16(1);
    u16(1);
    u32(16000);
    u32(32000);
    u16(2);
    u16(16);
    h += "data";
    u32(quint32(pcm.size()));
    writeText(file, h + pcm);
}
QString wavOf(const QString &txt) { return txt.left(txt.size() - 4) + QStringLiteral(".wav"); }
} // namespace

QObject *speechToolObject() { return speechObject(); }

void caseSR05()
{
    qputenv("QB_SPEECH_FAKE", "1");
    QObject *tool = speechObject();
    check(tool != nullptr, QStringLiteral("(the speech tool is loaded)"));
    if (!tool)
        return;
    const QString id = QStringLiteral("speech-transcription");
    speechtest::installCatalogModel();   // 0.100.0: the one model of the program's catalog (the fake engine reads it)
    toolhost::host().setSetting(id, QStringLiteral("deleteRecording"), false);
    const QString speechWav = ctx().work + QStringLiteral("/walk.wav");
    writeSpeechWav(speechWav, 12);
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w->project())
        return;
    // 0.100.0: there is no "Record only" switch any more: a recording is only sound, its text comes with Transcribe (needs the model)
    check(!boolOf(tool, "modelMissing"), QStringLiteral("Record first, Transcribe afterwards: the model is installed for the later Transcribe"));
    auto idle = [tool](int ms) { return waitFor([tool] { return !boolOf(tool, "isBusy") && !boolOf(tool, "isRecording"); }, ms); };
    step(QStringLiteral("three recordings, Record only, while typing in a scene"));
    QStringList texts;
    QString typedModel;
    for (int i = 0; i < 3; ++i) {
        bool started = false;
        QMetaObject::invokeMethod(tool, "startRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, speechWav));
        texts << stringOf(tool, "recordingFile");
        if (TextEditor *e = showDoc(w, itemByTitle(w->project(), QStringLiteral("Scene 22"))))
            typedModel = typeLikeWriter(e, QLatin1Char('\n') + atParagraphs(200 + quint32(i), 60).join(QLatin1Char('\n')), 200 + quint32(i));
        idle(60000);
        settle(300);
        check(started, QStringLiteral("recording %1 starts").arg(i + 1), stringOf(tool, "lastError"));
    }
    int wavs = 0;
    for (const QString &t : texts)
        if (QFileInfo::exists(wavOf(t)) && !QFileInfo::exists(t) && QFileInfo(wavOf(t)).size() > 32000)
            ++wavs;
    check(wavs == 3, QStringLiteral("each is a recording (.wav) without text yet"), texts.join(QLatin1String(", ")));
    // the transcriptions folder as it arrives on another computer (here: another folder)
    step(QStringLiteral("Transcribe All on the other computer while typing"));
    const QString folder = QFileInfo(texts.value(0)).absolutePath();
    const QString other = ctx().work + QStringLiteral("/other-computer/Transcriptions");
    copyTree(folder, other);
    toolhost::host().setSetting(id, QStringLiteral("folder"), other);
    QObject *panel = w->findChild<QWidget *>(QStringLiteral("speechPanel"));
    int pending = -1;
    if (panel) {
        QMetaObject::invokeMethod(panel, "refresh", Qt::DirectConnection);
        QMetaObject::invokeMethod(panel, "pendingCount", Qt::DirectConnection, Q_RETURN_ARG(int, pending));
    }
    int queued = 0;
    QMetaObject::invokeMethod(tool, "transcribeAll", Qt::DirectConnection, Q_RETURN_ARG(int, queued));
    if (TextEditor *e = showDoc(w, itemByTitle(w->project(), QStringLiteral("Scene 22"))))
        typedModel = typeLikeWriter(e, QLatin1Char('\n') + atParagraphs(300, 60).join(QLatin1Char('\n')), 300);
    idle(120000);
    settle(500);
    QStringList done;
    for (const QString &t : texts) {
        const QString there = other + QLatin1Char('/') + QFileInfo(t).fileName();
        if (readText(there).contains(QLatin1String("Piece 1")) && !QFileInfo::exists(there + QStringLiteral(".part")))
            done << QFileInfo(there).fileName();
    }
    if (!panel)
        note(QStringLiteral("(the Transcriptions tab was not made yet: its count of waiting recordings is not checked)"));
    check((!panel || pending == 3) && queued == 3 && done.size() == 3,
          QStringLiteral("on the other computer the three recordings wait; Transcribe All writes their texts while the writer types"),
          QStringLiteral("pending %1, queued %2, done: %3").arg(pending).arg(queued).arg(done.join(QLatin1String(", "))));
    check(!readText(texts.value(0)).contains(QLatin1String("Piece")) && QFileInfo::exists(wavOf(texts.value(0))),
          QStringLiteral("... the first computer's folder is not touched (its recordings still wait there)"));
    step(QStringLiteral("a fourth recording; the project is closed while its text is written"));
    {
        bool started = false;
        QMetaObject::invokeMethod(tool, "startRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, speechWav));
        const QString t4 = stringOf(tool, "recordingFile");
        idle(60000);
        settle(300);
        bool going = false;
        QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, going), Q_ARG(QString, wavOf(t4)));
        settle(100);
        const QString projectPath = w->project()->indexPath();
        const bool closed = w->closeProject();
        idle(60000);
        settle(400);
        const bool partGone = !QFileInfo::exists(t4 + QStringLiteral(".part"));
        const bool whole = QFileInfo::exists(t4) ? readText(t4).contains(QLatin1String("Piece")) : QFileInfo::exists(wavOf(t4));
        fact(QStringLiteral("S-R05 closing the project during a transcription"),
             QFileInfo::exists(t4) ? QStringLiteral("the text was finished") : QStringLiteral("the recording waits again"));
        check(started && going && closed && partGone && whole,
              QStringLiteral("closing the project during a transcription: no half text is left, the recording or its whole text is there"));
        w->openProject(projectPath);
        settle(500);
    }
    if (w->project()) {
        BinderItem *s = itemByTitle(w->project(), QStringLiteral("Scene 22"));
        check(s && rawText(w->project()->docs()->text(s->id)) == typedModel,
              QStringLiteral("the scene typed into during the recordings and transcriptions is saved whole"));
        finishProject(w);
    }
    dropWindow(w);
}

// ================================================================ S-R02 recording with real recognition
// the sample recording of whisper.cpp: beside the build's tool plug-ins, or in the installed part (on the tablet the part built into
// the app, whose package keeps it under speech/samples: Android 0.106.0, U-23)
QString jfkSample()
{
    // (Android 0.106.0, the Android phase: A-R02 found none) the installed part's speech data where the program itself looks (on the
    // tablet the data of a part lies apart from its code, which is in the app's own folder)
    for (const QString &d : addons::contentDirs(QStringLiteral("speech")))
        if (QFileInfo::exists(d + QStringLiteral("/samples/jfk.wav")))
            return d + QStringLiteral("/samples/jfk.wav");
    for (const QString &c : {ctx().buildDir + QStringLiteral("/tool-plugins/speech/samples/jfk.wav"), addons::addonsRoot() + QStringLiteral("/speech-transcription/samples/jfk.wav"),
                             addons::addonsRoot() + QStringLiteral("/speech-transcription/speech/samples/jfk.wav"),
                             ctx().buildDir + QStringLiteral("/whisper-src/whisper.cpp/samples/jfk.wav")})
        if (QFileInfo::exists(c))
            return c;
    return QString();
}

void caseSR02()
{
    // 0.100.0: record first, Transcribe afterwards, one model. The real model is the file of QB_SPEECH_MODEL_FILE (a Whisper model with the
    // catalog model's header, put where the program keeps the catalog's model); the real engine is needed too.
    QObject *tool = speechObject();
    const QString model = qEnvironmentVariable("QB_SPEECH_MODEL_FILE");
    const QString jfk = jfkSample();
    if (!tool || !QFileInfo::exists(model) || jfk.isEmpty()) {
        note(QStringLiteral("[S] no tool, no model file (QB_SPEECH_MODEL_FILE) or no jfk.wav: left out"));
        return;
    }
    const QString id = QStringLiteral("speech-transcription");
    const QString installed = speechtest::installCatalogModel();
    QFile::remove(installed);
    if (!QFile::copy(model, installed)) {
        check(false, QStringLiteral("(the model file is put in place)"), installed);
        return;
    }
    // 0.100.0 (STF4): the program's timing lines (QB_TIMING, set by main for this case) go to a file; the speech lines become facts
    const QString timingFile = ctx().dir + QStringLiteral("/timing.txt");
#ifdef Q_OS_WIN
    std::freopen(timingFile.toLocal8Bit().constData(), "w", stderr);
#else
    const int timingFd = ::open(timingFile.toLocal8Bit().constData(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (timingFd >= 0)
        ::dup2(timingFd, 2);
#endif
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w->project())
        return;
    // the settings the tool has since 1.10: "device" ("cpu", "auto" = the graphics card when there is one) and "careful" (beam search); the
    // settings "gpu", "threads" and "quality" of earlier versions are gone. The hint is English like the sample: a hint in another language
    // would steer the model away from it. Qt's warnings of the run are kept and named in each result.
    static QStringList warnings;
    static QtMessageHandler previous = nullptr;
    warnings.clear();
    previous = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &ctx, const QString &msg) {
        if (type != QtDebugMsg && warnings.size() < 40)
            warnings << msg.left(200);
        if (previous)
            previous(type, ctx, msg);
    });
    toolhost::host().setSetting(id, QStringLiteral("main"), QStringLiteral("en"));
    toolhost::host().setSetting(id, QStringLiteral("fallback"), QString());
    toolhost::host().setSetting(id, QStringLiteral("hint"), QStringLiteral("Americans, country, fellow citizens"));
    int run = 0;
    for (const QString &device : {QStringLiteral("cpu"), QStringLiteral("auto")}) {
        for (const bool careful : {false, true}) {
            ++run;
            const QString name = QStringLiteral("%1, %2").arg(device == QLatin1String("cpu") ? QStringLiteral("processor") : QStringLiteral("graphics card if there is one"),
                                                               careful ? QStringLiteral("careful") : QStringLiteral("fast"));
            toolhost::host().setSetting(id, QStringLiteral("device"), device);
            toolhost::host().setSetting(id, QStringLiteral("careful"), careful);
            warnings.clear();
            bool started = false;
            QMetaObject::invokeMethod(tool, "startRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, jfk));
            const QString file = stringOf(tool, "recordingFile");
            waitFor([tool] { return !boolOf(tool, "isBusy") && !boolOf(tool, "isRecording"); }, 120000);
            settle(300);
            const QString wav = wavOf(file);
            const qint64 wavSize = QFileInfo(wav).size();
            QElapsedTimer t;
            t.start();
            bool going = false;
            std::fprintf(stderr, "cs: run %d starts (%s)\n", run, qPrintable(name));
            std::fflush(stderr);
            QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, going), Q_ARG(QString, wav));
            // the typing gate runs while the model works; the time of the transcription itself is taken when its text file appears
            if (TextEditor *e = showDoc(w, textItems(w->project()).value(5)); e && run == 1)
                for (const QString &profile : {QStringLiteral("slow"), QStringLiteral("fast")})
                    typingGate(e, profile, 60, QStringLiteral("S-R02 while the model runs"));
            // at most 5 minutes per run (the whole case has 4 runs within its budget); the text file is looked at afterwards, so a run
            // that writes no text ends with its detail instead of waiting
            const bool ended = waitFor([&] { return !boolOf(tool, "isBusy") && !boolOf(tool, "isTranscribingRecording"); }, 300000);
            std::fprintf(stderr, "cs: run %d ends\n", run);
            std::fflush(stderr);
            // the steps of this run: the start in the window thread, the model's load in the work thread, the registry's calls and
            // the moments the window thread was held up (STF4)
            {
                QStringList lines;
                bool in = false;
                for (const QString &line : readText(timingFile).split(QLatin1Char('\n'))) {
                    if (line.startsWith(QStringLiteral("cs: run %1 starts").arg(run)))
                        in = true;
                    else if (line.startsWith(QStringLiteral("cs: run %1 ends").arg(run)))
                        in = false;
                    else if (in && line.startsWith(QLatin1String("timing: ")) && !line.contains(QLatin1String("modelUsed")))
                        lines << line.mid(8);
                }
                fact(QStringLiteral("S-R02 %1: timing").arg(name), lines.isEmpty() ? QStringLiteral("(no timing lines)") : lines.join(QLatin1String(" | ")));
            }
            const QString text = readText(file);
            const QString detail = QStringLiteral("recording %1 bytes, started %2, transcribe %3, ended %4, text '%5', tool error '%6', Qt warnings: %7")
                                       .arg(wavSize).arg(started).arg(going).arg(ended).arg(text.left(200), stringOf(tool, "lastError"), warnings.join(QLatin1String(" | ")));
            fact(QStringLiteral("S-R02 %1: s of work per s of speech").arg(name), QStringLiteral("%1 (%2)").arg(double(t.elapsed()) / 11000.0).arg(run == 1 ? QStringLiteral("includes the typing gates") : QStringLiteral("transcription only")));
            fact(QStringLiteral("S-R02 %1: result").arg(name), detail);
            check(started && going && ended && text.contains(QLatin1String("country"), Qt::CaseInsensitive), QStringLiteral("the JFK sample holds its key words (%1)").arg(name), detail);
        }
    }
    qInstallMessageHandler(previous);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ S-R03 speech options and models
void caseSR03()
{
    const QByteArray body = QByteArray("not the model\n").repeated(2000);
    QJsonObject entry{{"id", "whisper-large-v3-turbo-q8"}, {"title", "Test Speech Model"}, {"kinds", QJsonArray{"asr"}}, {"engine", "whisper"},
                      {"languages", QJsonArray{"en"}}, {"memoryMB", 40}, {"sizeMB", 1}, {"model", "ggml-large-v3-turbo-q8_0.bin"}, {"license", "MIT"},
                      {"files", QJsonArray{QJsonObject{{"name", "ggml-large-v3-turbo-q8_0.bin"}, {"asset", "asr--m"}, {"size", body.size()},
                                                       {"sha256", QString::fromLatin1(QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex())}}}}};
    const QString catalogFile = ctx().work + QStringLiteral("/sr03-catalog.json");
    writeText(catalogFile, QJsonDocument(QJsonObject{{"format", 1}, {"release", "models-6"}, {"models", QJsonArray{entry}}}).toJson());
    qputenv("QB_AI_CATALOG", catalogFile.toUtf8());
    // 0.64.1: the local test server is not the official source; its models are read after a yes (test switch)
    QObject *tool = speechObject();
    if (!tool) {
        note(QStringLiteral("[S] the speech tool is not loaded"));
        return;
    }
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w->project())
        return;
    QStringList controls;
    ScopedWaiter waiter(QDialog::staticMetaObject.className());
    withModal<QDialog>(500, [&controls](QDialog *d) {
        for (QWidget *x : d->findChildren<QWidget *>())
            if (x->objectName().startsWith(QLatin1String("speech")) && x->isVisible())
                controls << x->objectName();
        shot(d, QStringLiteral("speech-options"));
        d->reject();
    }, 100, waiter.alive);
    w->toolShowOptions(QStringLiteral("speech-transcription"));
    settle(1200);
    fact(QStringLiteral("S-R03 the controls of the Speech section"), controls.join(QLatin1String(", ")));
    // 0.100.0: the model comes through the program's download window (AiDownloads) from the address of the catalog; a source that does not
    // answer (nothing listens there) ends the download with a message and installs nothing. The catalog of this case (read at its
    // first use) holds the speech model under its real id with a small file.
    qputenv("QB_AI_MODEL_SOURCE", "http://127.0.0.1:9/");
    speechtest::removeCatalogModel();
    check(boolOf(tool, "modelMissing"), QStringLiteral("(no speech model is installed at the start)"));
    QString message;
    bool ok = true;
    bool ended = false;
    QElapsedTimer t;
    t.start();
    const QMetaObject::Connection c = QObject::connect(&AiDownloads::instance(), &AiDownloads::finished, [&](const QString &what, bool good, const QString &msg) {
        if (what != QLatin1String("whisper-large-v3-turbo-q8"))
            return;
        ended = true;
        ok = good;
        message = msg;
    });
    AiDownloads::instance().download(QStringLiteral("whisper-large-v3-turbo-q8"));
    waitFor([&] { return ended; }, 120000);
    QObject::disconnect(c);
    fact(QStringLiteral("S-R03 a source that does not answer (ms): message"), QStringLiteral("%1: %2").arg(t.elapsed()).arg(message));
    check(ended && !ok && !message.isEmpty(), QStringLiteral("a source that does not answer gives a message"), message);
    check(boolOf(tool, "modelMissing"), QStringLiteral("... and no model is installed by it (Transcribe stays struck through)"));
    qunsetenv("QB_AI_MODEL_SOURCE");
    qunsetenv("QB_AI_CATALOG");
    // (a file of one's own that is no model is refused by the add-on "Transcription Model": case S-R07)
    finishProject(w);
    dropWindow(w);
}

// ================================================================ S-R04 from dictation to the manuscript
void caseSR04()
{
    qputenv("QB_SPEECH_FAKE", "1");
    QObject *tool = speechObject();
    if (!tool) {
        note(QStringLiteral("[S] the speech tool is not loaded"));
        return;
    }
    const QString id = QStringLiteral("speech-transcription");
    Q_UNUSED(id);
    speechtest::installCatalogModel();   // 0.100.0: the one model of the program's catalog (the fake engine reads it)
    const QString wav = ctx().work + QStringLiteral("/outline.wav");
    writeSpeechWav(wav, 8);
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    Project *p = w->project();
    if (!p)
        return;
    int steps = 0;
    bool started = false;
    QMetaObject::invokeMethod(tool, "startRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, wav));
    ++steps;
    const QString file = stringOf(tool, "recordingFile");
    waitFor([tool] { return !boolOf(tool, "isBusy"); }, 120000);
    // 0.100.0: the dictation is recorded first (a WAV file); Transcribe afterwards writes its text
    check(started && QFileInfo(wavOf(file)).size() > 32000 && !QFileInfo::exists(file), QStringLiteral("the dictation is recorded (sound only, no text yet)"), stringOf(tool, "lastError"));
    bool going = false;
    QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, going), Q_ARG(QString, wavOf(file)));
    waitFor([tool] { return !boolOf(tool, "isBusy"); }, 120000);
    settle(300);
    QString text = readText(file);
    check(going && !text.isEmpty(), QStringLiteral("the dictation is written"), text.left(120));
    // corrected in the tab (here: in the file, as the tab writes it), copied into a new scene
    text.replace(QStringLiteral("Piece"), QStringLiteral("Corrected piece"));
    writeText(file, text.toUtf8());
    ++steps;
    BinderItem *chapter = p->draft()->children.value(0) ? p->draft()->children.value(0)->children.value(0) : p->draft();
    BinderItem *scene = p->model()->createItem(chapter, -1, ItemType::Text, QStringLiteral("Dictated scene"));
    TextEditor *e = showDoc(w, scene);
    ++steps;
    if (e) {
        QTextCursor c(e->document());
        c.insertText(text.trimmed() + QStringLiteral(" She said \"yes\"."));
        ++steps;
        QTextCursor all(e->document());
        all.select(QTextCursor::Document);
        e->setTextCursor(all);
        chooseByMenu(w, QStringLiteral("style:Block Quote"));
        ++steps;
    }
    {
        ScopedWaiter waiter(ConvertQuotesDialog::staticMetaObject.className());
        withModal<ConvertQuotesDialog>(300, [](ConvertQuotesDialog *d) {
            d->convert(false);
            d->reject();
        }, 100, waiter.alive);
        w->convertQuotes(true, QStringLiteral("en"), w);
        settle(400);
    }
    ++steps;
    chapter->synopsis += QStringLiteral(" See the dictated scene (qb://%1).").arg(scene->id);
    p->notifyItemChanged(chapter);
    ++steps;
    fact(QStringLiteral("S-R04 steps for U-13"), steps);
    check(docText(p, scene).contains(QLatin1String("Corrected piece")), QStringLiteral("the scene holds the corrected text"));
    check(readText(file).contains(QLatin1String("Corrected piece")), QStringLiteral("the transcription file stays as edited"));
    finishProject(w);
    dropWindow(w);
}

// ================================================================ S-A06 tool extensions of the interface 1.1
void caseSA06()
{
    QObject *tool = speechObject();
    if (!tool) {
        note(QStringLiteral("[S] the speech tool is not loaded"));
        return;
    }
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w->project())
        return;
    QStringList seen;
    for (QWidget *x : w->findChildren<QWidget *>())
        if (x->objectName().startsWith(QLatin1String("inspectorTab:")) || x->objectName().contains(QLatin1String("speech"), Qt::CaseInsensitive))
            seen << x->objectName();
    fact(QStringLiteral("S-A06 the tool's places in the window"), seen.join(QLatin1String(", ")));
    check(!seen.isEmpty(), QStringLiteral("the tool's inspector tab and toolbar button are there"));
    // a layout saved with the tool's tab, then the add-on removed and the layout chosen
    w->toolShowInspectorTab(QStringLiteral("speech-transcription"));
    withModal<QDialog>(300, [](QDialog *d) {
        if (auto *le = d->findChild<QLineEdit *>())
            le->setText(QStringLiteral("With speech tab"));
        d->accept();
    });
    chooseByMenu(w, QStringLiteral("layoutSave"));
    settle(400);
    QString err;
    const bool removed = addons::removeAddon(QStringLiteral("speech-transcription"), &err);
    fact(QStringLiteral("S-A06 the add-on removed while its tab is shown"), removed ? QStringLiteral("removed (restart pending)") : err);
    menuPath(w, QStringLiteral("View > Layout > With speech tab"));
    settle(400);
    checkCleanWindows(w);
    finishProject(w);
    dropWindow(w);
}

} // namespace cs
