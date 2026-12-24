// The functions and fixes of 0.105.0 (rc5) without a suite of their own (xvfb-run -a ./qb_v0105a_tests /tmp/shots; exit code =
// number of failed checks):
//   - 250 (Co-Op): the stream's arithmetic (collab/CoOp.h), a watcher's document taking the live edits (DocumentStore::applyLive), the
//     marks in the watcher's editor, and one window as writer and as watcher (ui/CoOpWindow.h) against a stand-in for the service
//   - 248: the default red of an inline annotation is made readable on the editor's paper, not on the window's colors
//   - 249: toolbars at the left and right edges (ui/BarPlaces.h, ui/BarDock.h), their places kept per computer
//   - (Android 0.109.2) a change of this window that the host repeats after a broken connection does not set the text back
// (244, Uninstall and the invitation links: qb_v0104a_tests; 250's stream through the host: qb_ls4_tests; with real programs: the system
// test's S-F09 and S-F10)
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/collab/CoOp.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/ServiceProtocol.h"
#include "core/collab/net/Frames.h"
#include "core/collab/net/MemLink.h"
#include "core/collab/proto/Messages.h"
#include "text/TextProps.h"
#include "text/TextUtil.h"
#include "ui/AppSettings.h"
#include "ui/BarDock.h"
#include "ui/BarPlaces.h"
#include "ui/CoOpWindow.h"
#include "ui/GripBar.h"
#include "ui/MainWindow.h"
#include "ui/MainWindowLiveSync.h"
#include "ui/Profiles.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QJsonArray>
#include <QMainWindow>
#include <QSettings>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <cstdio>

using namespace qb;
namespace coop = qb::collab::coop;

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
static void shot(QWidget *w, const QString &name) { w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png")); }
static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
}
static bool waitFor(const std::function<bool()> &cond, int ms)
{
    QElapsedTimer t;
    t.start();
    while (!cond() && t.elapsed() < ms)
        settle(20);
    return cond();
}

// ------------------------------------------------------------------ 250: the arithmetic
static void coopArithmetic()
{
    std::printf("== 250: Co-Op, the stream's arithmetic\n");
    {
        const coop::Edit e = coop::diff(QStringLiteral("The cat sat."), QStringLiteral("The black cat sat."));
        QString s = QStringLiteral("The cat sat.");
        check(e.pos == 4 && e.del == 0 && e.ins == QLatin1String("black ") && coop::apply(s, e) && s == QLatin1String("The black cat sat."),
              QStringLiteral("diff: one replacement, the common start and end left out"), QStringLiteral("%1 %2 '%3'").arg(e.pos).arg(e.del).arg(e.ins));
        const coop::Edit same = coop::diff(QStringLiteral("abc"), QStringLiteral("abc"));
        QString t = QStringLiteral("abc");
        check(same.del == 0 && same.ins.isEmpty() && !coop::apply(t, coop::Edit{2, 5, QString()}),
              QStringLiteral("equal texts give no edit; an edit past the end does not fit"));
        const coop::Edit rep = coop::diff(QStringLiteral("aaaa"), QStringLiteral("aa"));
        QString u = QStringLiteral("aaaa");
        check(coop::apply(u, rep) && u == QLatin1String("aa"), QStringLiteral("diff of repeated letters still makes the one text into the other"));
    }
    check(coop::carriable(QStringLiteral("words and more")) && !coop::carriable(QStringLiteral("a￼b"))
              && !coop::carriable(QString(QChar(0xFDD0))),
          QStringLiteral("a new paragraph is carried; a picture or a table's frame is not"));
    check(coop::sumOf(QStringLiteral("abc")) == coop::sumOf(QStringLiteral("abc")) && coop::sumOf(QStringLiteral("abc")) != coop::sumOf(QStringLiteral("abd")),
          QStringLiteral("the sum tells texts apart"));

    // the writer
    coop::Writer w;
    w.reset(QStringLiteral("Hello"));
    const QJsonObject first = w.take(QStringLiteral("d1"), 5);
    check(first.value(QStringLiteral("full")).toBool() && first.value(QStringLiteral("seq")).toInt() == 1,
          QStringLiteral("the writer's first message is the whole text"));
    check(w.take(QStringLiteral("d1"), 5).isEmpty(), QStringLiteral("nothing new: nothing to send"));
    check(w.change(5, 0, QStringLiteral(" world")) && w.shadow() == QLatin1String("Hello world"), QStringLiteral("a change goes into the shadow"));
    check(!w.change(0, 5, QStringLiteral("Hello")), QStringLiteral("a change of format only (the same letters) is no edit"));
    w.change(0, 11, QStringLiteral("Hello, world")); // (Qt reports the whole run: only the comma is new)
    const QJsonObject second = w.take(QStringLiteral("d1"), 12);
    coop::Message m;
    check(coop::read(second, &m) && !m.full && m.edits.size() == 2 && m.edits.at(1) == coop::Edit{5, 0, QStringLiteral(",")} && m.seq == 2
              && m.length == 12 && m.sum == coop::sumOf(QStringLiteral("Hello, world")),
          QStringLiteral("the edits since the last message, the length and the sum of the text after them"),
          QString::fromUtf8(QJsonDocument(second).toJson(QJsonDocument::Compact)));
    w.change(12, 0, QStringLiteral("￼"));
    check(w.needsFull(), QStringLiteral("a picture put in: the next message is the whole text"));
    coop::Message third;
    check(coop::read(w.take(QStringLiteral("d1"), 13), &third) && third.full && third.text == QStringLiteral("Hello, world￼"),
          QStringLiteral("... and it is"));
    // a long text in pieces
    coop::Writer big;
    big.reset(QString(coop::kMaxPiece * 3 + 17, QLatin1Char('x')));
    coop::Message bm;
    check(coop::read(big.take(QStringLiteral("d2"), 0), &bm) && bm.full && bm.text.size() == coop::kMaxPiece * 3 + 17,
          QStringLiteral("a text longer than a piece goes as several pieces of one message"));

    // what a message may hold
    QString why;
    QJsonObject bad = second;
    bad.insert(QStringLiteral("color"), QStringLiteral("red"));
    check(!coop::read(bad, nullptr, &why) && why == QLatin1String("color"), QStringLiteral("a color that is not #rrggbb is refused"), why);
    bad = second;
    bad.insert(QStringLiteral("edits"), QJsonArray{QJsonArray{-1, 0, QStringLiteral("x")}});
    check(!coop::read(bad, nullptr, &why), QStringLiteral("a negative position is refused"));
    bad = second;
    bad.insert(QStringLiteral("doc"), QString(65, QLatin1Char('d')));
    check(!coop::read(bad, nullptr, &why), QStringLiteral("a document id longer than 64 is refused"));
    bad = second;
    QJsonArray many;
    for (int i = 0; i <= coop::kMaxEdits; ++i)
        many.append(QJsonArray{0, 0, QStringLiteral("x")});
    bad.insert(QStringLiteral("edits"), many);
    check(!coop::read(bad, nullptr, &why), QStringLiteral("more than %1 edits in one message are refused").arg(coop::kMaxEdits));
    // the message on the wire
    {
        const QJsonObject wire = collab::proto::make(QLatin1String(collab::proto::T::LIVE), QStringLiteral("p1"), second);
        QString code;
        check(collab::proto::validate(wire, &code) && collab::proto::knownType(QLatin1String(collab::proto::T::LIVE))
                  && !collab::proto::isSessionType(QLatin1String(collab::proto::T::LIVE)),
              QStringLiteral("LIVE is a known message, checked on the wire, and handled outside the session (the service's handlers)"), code);
        QJsonObject noSum = wire;
        noSum.remove(QStringLiteral("sum"));
        check(!collab::proto::validate(noSum, &code), QStringLiteral("... without its sum it is refused on the wire"));
    }

    // the reader
    coop::Reader r;
    QString raw = QStringLiteral("stale");
    QList<coop::Edit> edits;
    coop::Message edit2;
    coop::read(second, &edit2);
    check(r.take(edit2, raw, &edits) == coop::Reader::Result::Ignored && raw == QLatin1String("stale"),
          QStringLiteral("a reader not in step takes no edits"));
    coop::Message full1;
    coop::read(first, &full1);
    check(r.take(full1, raw, &edits) == coop::Reader::Result::Applied && raw == QLatin1String("Hello") && r.inStep(),
          QStringLiteral("a full copy brings it in step (as one replacement)"));
    check(r.take(edit2, raw, &edits) == coop::Reader::Result::Applied && raw == QLatin1String("Hello, world"),
          QStringLiteral("the edits that follow are made"), raw);
    coop::Message gap = edit2;
    gap.seq = 9;
    check(r.take(gap, raw, &edits) == coop::Reader::Result::OutOfStep && !r.inStep(), QStringLiteral("a missed message: out of step"));
    check(r.take(third, raw, &edits) == coop::Reader::Result::OutOfStep && !r.inStep() && raw == QLatin1String("Hello, world"),
          QStringLiteral("a full copy that would put a picture's character in as plain text is not taken: the document waits for its commit"));
    coop::Message fourth = full1;
    fourth.seq = third.seq + 1;
    fourth.text = QStringLiteral("Hello, world!");
    fourth.length = int(fourth.text.size());
    fourth.sum = coop::sumOf(fourth.text);
    check(r.take(fourth, raw, &edits) == coop::Reader::Result::Applied && r.inStep() && raw == QLatin1String("Hello, world!"),
          QStringLiteral("the next full copy brings it back"));
    coop::Message picture = fourth;
    picture.seq = fourth.seq + 1;
    picture.text = QStringLiteral("Hello!");
    picture.length = int(picture.text.size());
    picture.sum = coop::sumOf(picture.text);
    QString withPicture = QStringLiteral("Hello, \uFFFC world!");
    check(r.take(picture, withPicture, &edits) == coop::Reader::Result::OutOfStep && withPicture.contains(QChar(0xFFFC)),
          QStringLiteral("... and one that would take a picture away is not taken either"));
    r.take(fourth, raw, &edits);
    coop::Message wrongSum = fourth;
    wrongSum.full = false;
    wrongSum.seq = fourth.seq + 1;
    wrongSum.edits = {coop::Edit{0, 0, QStringLiteral("Z")}};
    wrongSum.length = int(raw.size()) + 1;
    wrongSum.sum = 1;
    check(r.take(wrongSum, raw, &edits) == coop::Reader::Result::OutOfStep && !raw.startsWith(QLatin1Char('Z')),
          QStringLiteral("edits whose result has another sum are not taken: out of step"));
    check(coop::standardColor(QStringLiteral("device-a")) == coop::standardColor(QStringLiteral("device-a")) && coop::standardColor(QStringLiteral("x")).isValid()
              && coop::ownColor(QStringLiteral("#123456"), QStringLiteral("x")) == QColor(QStringLiteral("#123456"))
              && coop::ownColor(QString(), QStringLiteral("x")) == coop::standardColor(QStringLiteral("x")),
          QStringLiteral("a device's standard color stays the same; a color of its own comes first"));
}

// ------------------------------------------------------------------ 250: a watcher's document
static std::unique_ptr<Project> makeProject(const QString &parent, QString *docId)
{
    QString err;
    auto p = Project::create(parent, QStringLiteral("Coop Suite"), &err);
    if (!p)
        return p;
    BinderItem *a = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter One"));
    *docId = a->id;
    p->docs()->text(a->id)->setPlainText(QStringLiteral("First line.\nSecond line."));
    p->save(&err);
    return p;
}

static void coopDocument(const QString &tmp)
{
    std::printf("== 250: a watcher's document takes the live edits\n");
    QString id;
    auto p = makeProject(tmp + QStringLiteral("/doc"), &id);
    if (!p) {
        check(false, QStringLiteral("(the project is made)"));
        return;
    }
    QTextDocument *doc = p->docs()->text(id);
    const QString raw = DocumentStore::rawText(doc);
    check(raw == QStringLiteral("First line. Second line.") && raw.size() == doc->characterCount() - 1,
          QStringLiteral("the raw text: one character per cursor position, a paragraph as U+2029"), raw);
    QTextCursor bold(doc);
    bold.setPosition(0);
    bold.setPosition(5, QTextCursor::KeepAnchor);
    QTextCharFormat bf;
    bf.setFontWeight(QFont::Bold);
    bold.mergeCharFormat(bf);
    p->save();
    const bool applied = p->docs()->applyLive(id, {qMakePair(11, qMakePair(0, QStringLiteral(" More A new paragraph."))), qMakePair(0, qMakePair(5, QStringLiteral("Early")))});
    check(applied && doc->toPlainText() == QStringLiteral("Early line. More\nA new paragraph.\nSecond line."),
          QStringLiteral("the edits are made in order; U+2029 makes a new paragraph"), doc->toPlainText());
    QTextCursor at(doc);
    at.setPosition(2);
    check(at.charFormat().fontWeight() == QFont::Bold, QStringLiteral("the text takes the format of the text around it (the bold start stays bold)"));
    check(!doc->isModified() && !doc->isUndoAvailable() && !p->docs()->hasDirty(),
          QStringLiteral("no change of this device: not modified, no undo step, nothing to save"));
    check(!p->docs()->applyLive(id, {qMakePair(500, qMakePair(1, QString()))}), QStringLiteral("an edit outside the text is refused"));
    check(p->docs()->reload(id) && doc->toPlainText() == QStringLiteral("First line.\nSecond line."),
          QStringLiteral("the next reload (the commit) reads the file as before: it is not held up"), doc->toPlainText());
    QTextCursor typing(doc);
    typing.movePosition(QTextCursor::End);
    typing.insertText(QStringLiteral(" typed"));
    check(!p->docs()->applyLive(id, {qMakePair(0, qMakePair(0, QStringLiteral("x")))}) && doc->toPlainText().endsWith(QLatin1String("typed")),
          QStringLiteral("a document with an unsaved change of this device takes no live edit"));
}

// ------------------------------------------------------------------ 250: the marks in a watcher's editor
static void coopMarks(const QString &tmp)
{
    std::printf("== 250: the writer's mark in a watcher's editor\n");
    QString id;
    auto p = makeProject(tmp + QStringLiteral("/marks"), &id);
    if (!p)
        return;
    TextEditor ed;
    ed.resize(500, 300);
    ed.setProjectDocument(p.get(), p->item(id), p->docs()->text(id));
    ed.show();
    settle(150);
    TextEditor::CoOpMark m;
    m.cursor = 5;
    m.color = QColor(QStringLiteral("#e6194b"));
    m.name = QStringLiteral("Desk");
    m.tints = {TextEditor::CoOpTint{0, 5, 80}};
    TextEditor::setCoOpMarks(p.get(), id, m);
    settle(100);
    bool tinted = false;
    for (const QTextEdit::ExtraSelection &s : ed.extraSelections())
        tinted = tinted || (s.cursor.selectionStart() == 0 && s.cursor.selectionEnd() == 5 && s.format.background().color().rgb() == m.color.rgb());
    check(ed.property("qbCoOpCursor").toInt() == 5 && ed.property("qbCoOpName").toString() == QLatin1String("Desk")
              && ed.property("qbCoOpColor").toString() == QLatin1String("#e6194b") && ed.property("qbCoOpTints").toInt() == 1 && tinted,
          QStringLiteral("the editor of the document takes the mark: the cursor, the name, the color, the tinted text"));
    shot(&ed, QStringLiteral("01-coop-mark"));
    TextEditor::setCoOpMarks(p.get(), id, TextEditor::CoOpMark());
    settle(50);
    check(ed.property("qbCoOpCursor").toInt() == -1 && ed.extraSelections().isEmpty(), QStringLiteral("an empty mark takes it all away"));
}

// ------------------------------------------------------------------ 250: one window as writer and as watcher
namespace {
// the service's end of a window's link: what the window sent
struct FakeService {
    collab::net::MemLink *end = nullptr;
    QList<QJsonObject> got;
    QList<QJsonObject> of(const char *type) const
    {
        QList<QJsonObject> l;
        for (const QJsonObject &o : got)
            if (collab::local::typeOf(o) == QLatin1String(type))
                l << o;
        return l;
    }
};
} // namespace

static void coopWindow(const QString &tmp)
{
    std::printf("== 250: one window, writer and watcher\n");
    QString id;
    auto p = makeProject(tmp + QStringLiteral("/window"), &id);
    if (!p)
        return;
    collab::net::MemLink::Pair pair = collab::net::MemLink::createPair(QByteArray(32, 's'), QByteArray(32, 'w'), nullptr);
    FakeService svc;
    svc.end = pair.a;
    QObject::connect(pair.a, &collab::net::Link::frameReceived, pair.a, [&svc](const collab::net::Frame &f) {
        bool ok = false;
        const QJsonObject o = f.object(&ok);
        if (ok)
            svc.got << o;
    });
    auto *client = new collab::ServiceClient(pair.b);
    TextEditor ed;
    ed.resize(500, 300);
    ed.setProjectDocument(p.get(), p->item(id), p->docs()->text(id));
    ed.show();
    settle(100);
    QSettings().setValue(QStringLiteral("livesync/coopColor"), QStringLiteral("#4363d8"));
    CoOpWindow coop(client, p.get());
    auto tellMine = [&](const QStringList &mine) {
        svc.end->send(collab::net::Frame::json(
            collab::local::msg(collab::local::STATE, {{"uuid", QString()}, {"mine", QJsonArray::fromStringList(mine)}})));
        settle(50);
    };
    // the writer: the lock was granted (the service says so), the writer types
    tellMine({QStringLiteral("doc:") + id});
    check(client->holds(QStringLiteral("doc:") + id), QStringLiteral("(the window holds the document's lock)"));
    coop.lockGranted(id);
    QTextDocument *doc = p->docs()->text(id);
    QTextCursor c(doc);
    c.movePosition(QTextCursor::End);
    ed.setTextCursor(c);
    ed.setFocus();
    for (const QChar ch : QStringLiteral(" Live!"))
        ed.textCursor().insertText(QString(ch));
    check(waitFor([&] { return !svc.of(collab::local::LIVE).isEmpty(); }, 2000), QStringLiteral("the window sends its changes as a live stream"));
    settle(300);
    coop::Reader reader;
    QString copy = QStringLiteral("");
    QList<coop::Edit> edits;
    bool fine = true, ownColor = true, ownWindow = true;
    for (const QJsonObject &o : svc.of(collab::local::LIVE)) {
        coop::Message m;
        fine = fine && coop::read(o.value(QStringLiteral("live")).toObject(), &m) && reader.take(m, copy, &edits) != coop::Reader::Result::OutOfStep;
        ownColor = ownColor && m.color == QLatin1String("#4363d8");
        ownWindow = ownWindow && m.window == coop.windowId();
    }
    check(fine && reader.inStep() && copy == DocumentStore::rawText(doc) && ownColor && ownWindow,
          QStringLiteral("a copy that follows the stream has the writer's text; the messages carry the color and the window"), copy);
    check(svc.of(collab::local::LIVE).size() <= 4, QStringLiteral("six keys in a moment are a few messages, not one per key (at most every 80 ms)"),
          QString::number(svc.of(collab::local::LIVE).size()));
    check(coop.writes(id), QStringLiteral("the window is the writer of the document"));
    // the token goes 5 s after the last change: a last full copy, the save, then the lock
    const int before = int(svc.of(collab::local::LIVE).size());
    QElapsedTimer t;
    t.start();
    const bool unlocked = waitFor([&] { return !svc.of(collab::local::UNLOCK).isEmpty(); }, 9000);
    const qint64 after = t.elapsed();
    const QJsonArray res = unlocked ? svc.of(collab::local::UNLOCK).first().value(QStringLiteral("resources")).toArray() : QJsonArray();
    check(unlocked && res.contains(QStringLiteral("doc:") + id) && after >= 4000 && after <= 7000,
          QStringLiteral("about 5 s after the last change the window gives the document's lock up"), QString::number(after));
    bool lastFull = false;
    const QList<QJsonObject> lives = svc.of(collab::local::LIVE);
    if (lives.size() > before)
        lastFull = lives.last().value(QStringLiteral("live")).toObject().value(QStringLiteral("full")).toBool();
    check(lastFull, QStringLiteral("... after a last full copy of the text"));
    check(!doc->isModified() || !p->docs()->hasDirty(), QStringLiteral("... and after the save"));
    tellMine({}); // (the service confirms: the lock is given up)
    settle(400);
    check(!coop.writes(id), QStringLiteral("the window writes it no more"));

    // the watcher: another device writes; this window shows it
    coop::Writer other;
    other.reset(DocumentStore::rawText(doc));
    auto send = [&](bool full = false) {
        coop::Message m;
        coop::read(other.take(id, int(other.shadow().size()), full), &m);
        m.from = QStringLiteral("dev-other");
        m.name = QStringLiteral("Laptop");
        m.window = QStringLiteral("w-other");
        coop.take(coop::write(m));
    };
    send(true);
    other.change(int(other.shadow().size()), 0, QStringLiteral(" From afar."));
    send();
    check(doc->toPlainText().endsWith(QLatin1String("From afar.")) && coop.watchedInStep(id) && coop.appliedCount() >= 1,
          QStringLiteral("another device's words come into the document"), doc->toPlainText().right(40));
    check(ed.property("qbCoOpName").toString() == QLatin1String("Laptop") && ed.property("qbCoOpTints").toInt() >= 1
              && ed.property("qbCoOpColor").toString() == coop::standardColor(QStringLiteral("dev-other")).name(),
          QStringLiteral("its name at its cursor, its new words tinted, in its standard color (it sent none)"));
    check(!doc->isModified() && !p->docs()->hasDirty(), QStringLiteral("nothing of it is a change of this window"));
    check(coop.deferReload(id), QStringLiteral("a commit while it writes is read later (the stream is newer)"));
    bool reloaded = false;
    QObject::connect(&coop, &CoOpWindow::reloadNow, &coop, [&](const QString &d) { reloaded = d == id; });
    const bool faded = waitFor([&] { return ed.property("qbCoOpTints").toInt() == 0; }, 7000);
    check(faded, QStringLiteral("the tint is gone 5 s after the words came"));
    check(waitFor([&] { return reloaded && ed.property("qbCoOpCursor").toInt() == -1; }, 6000),
          QStringLiteral("once the stream stopped the commit is read, and the writer's mark goes"));
    // a stream of this window itself is not taken
    coop::Message mine;
    coop::read(other.take(id, 0, true), &mine);
    mine.window = coop.windowId();
    const int applied = coop.appliedCount();
    coop.take(coop::write(mine));
    check(coop.appliedCount() == applied, QStringLiteral("a window ignores its own stream"));
    QSettings().remove(QStringLiteral("livesync/coopColor"));
    coop.stop();
    delete client;
    delete pair.a;
}

// ------------------------------------------------------------------ 0.109.2: a change the host repeats
// The connection breaks after the host took a change and before its answer came; the writer goes on, and the program saves. When the
// connection is back the host tells the change again ("replayed", which the service hands on as one that is not the window's own). The
// file then holds the host's text, which lacks what the writer typed since: the window read it, and the words were gone (S-F01 on two
// emulated tablets, 2026-12-22).
static void ownChangeRepeated(const QString &tmp)
{
    std::printf("== 0.109.2: the window's own change, told again after a broken connection\n");
    QString id;
    QString folder;
    {
        auto p = makeProject(tmp + QStringLiteral("/repeated"), &id);
        if (!p)
            return;
        folder = p->folderPath();
    }
    const QString uuid = QStringLiteral("11111111-2222-3333-4444-555555555555");
    const QString path = QStringLiteral("content/") + id + QStringLiteral("/text.md");
    collab::net::MemLink::Pair pair = collab::net::MemLink::createPair(QByteArray(32, 's'), QByteArray(32, 'w'), nullptr);
    auto tell = [end = pair.a](const char *type, const QJsonObject &body) { end->send(collab::net::Frame::json(collab::local::msg(type, body))); };
    const QJsonObject state{{"uuid", uuid}, {"ready", true}, {"state", 1}, {"mine", QJsonArray{QStringLiteral("doc:") + id}}};
    int submitted = 0;
    QObject::connect(pair.a, &collab::net::Link::frameReceived, pair.a, [&](const collab::net::Frame &f) {
        bool ok = false;
        const QJsonObject o = f.kind == collab::net::Frame::Json ? f.object(&ok) : QJsonObject();
        if (!ok)
            return;
        if (collab::local::typeOf(o) == QLatin1String(collab::local::ATTACH)) {
            QJsonObject a = state;
            a.insert(QStringLiteral("re"), o.value(QStringLiteral("id")));
            a.insert(QStringLiteral("ok"), true);
            tell(collab::local::ATTACHED, a);
        } else if (collab::local::typeOf(o) == QLatin1String(collab::local::SUBMIT)) {
            ++submitted;
            tell(collab::local::SUBMITTED, {{"re", o.value(QStringLiteral("id"))}, {"ok", true}, {"opId", QStringLiteral("op-%1").arg(submitted)}});
        }
    });
    auto *client = new collab::ServiceClient(pair.b);
    const bool attached = client->attach(folder, false).ok;
    QString err;
    auto p = Project::open(folder, &err, client->follower());
    check(attached && p, QStringLiteral("(a window takes a shared project)"), err);
    if (!attached || !p)
        return;
    {
        MainWindow w;
        LiveSyncGlue glue(&w, client);
        glue.begin(p.get());
        QTextDocument *doc = p->docs()->text(id);
        auto type = [&](const QString &words) {
            QTextCursor c(doc);
            c.movePosition(QTextCursor::End);
            c.insertText(words);
            const int before = submitted;
            p->save(&err);
            return waitFor([&] { return submitted > before; }, 3000);
        };
        auto fileHas = [&](const QByteArray &text) {
            QFile f(folder + QLatin1Char('/') + path);
            if (f.open(QIODevice::WriteOnly))
                f.write(text);
        };
        auto event = [&](int seq, const QString &op, const QString &actor, bool own) {
            tell(collab::local::EVENT, {{"uuid", uuid}, {"seq", seq}, {"opId", op}, {"actor", actor}, {"own", own}, {"ops", QJsonArray()},
                                        {"paths", QJsonArray{path}}, {"revs", QJsonObject()}});
            settle(150);
        };
        check(type(QStringLiteral(" Before the break.")) && type(QStringLiteral(" After the break.")),
              QStringLiteral("(two saves are two changes on their way to the host)"), QString::number(submitted));
        check(!p->docs()->hasDirty(), QStringLiteral("(everything is saved: nothing unsaved protects the text)"));
        const QString typed = doc->toPlainText();
        fileHas("First line.\n\nSecond line. Before the break.\n");
        event(1, QStringLiteral("op-1"), QStringLiteral("me"), false);
        check(doc->toPlainText() == typed, QStringLiteral("the window's own first change, told again: the words typed after it stay"), doc->toPlainText());
        fileHas("First line.\n\nSecond line. Before the break. After the break.\n");
        event(2, QStringLiteral("op-2"), QStringLiteral("me"), true);
        check(doc->toPlainText() == typed, QStringLiteral("... and its second one arrives as usual"), doc->toPlainText());
        fileHas("Another device wrote this.\n");
        event(3, QStringLiteral("op-other"), QStringLiteral("dev-other"), false);
        check(doc->toPlainText() == QLatin1String("Another device wrote this."), QStringLiteral("a change of another device is read as before"), doc->toPlainText());
        fileHas("This device wrote this before it was started again.\n");
        event(4, QStringLiteral("op-earlier"), QStringLiteral("me"), false);
        check(doc->toPlainText() == QLatin1String("This device wrote this before it was started again."),
              QStringLiteral("... and so is one of this device that this window did not write"), doc->toPlainText());
        fileHas("This waited since before the program was started again.\n");
        event(5, QStringLiteral("op-waited"), QStringLiteral("me"), true);
        check(doc->toPlainText() == QLatin1String("This waited since before the program was started again."),
              QStringLiteral("... also when it waited to be sent and comes as a new one"), doc->toPlainText());
        tell(collab::local::STATE, {{"uuid", uuid}, {"ready", true}, {"state", 1}, {"mine", QJsonArray()}}); // (the locks are given up)
        settle(100);
        glue.end();
        p.reset();
    }
    delete pair.a;
}

// ------------------------------------------------------------------ 0.110.0: keys typed after a takeover
// Another device takes the document over while this window's writer goes on typing. The keys waited and the lock was asked for again and
// again for 8 s, because the new writer had not written yet: once it paused for 5 s, this window could get the document back by itself,
// typed the waiting keys into the text, and the new writer's first keys were refused (S-F02 on two emulated tablets, 2026-12-24).
static void keysAfterTakeover(const QString &tmp)
{
    std::printf("== 0.110.0: another device takes the document over while this window types on\n");
    QString id;
    QString folder;
    {
        auto p = makeProject(tmp + QStringLiteral("/takeover"), &id);
        if (!p)
            return;
        folder = p->folderPath();
    }
    const QString uuid = QStringLiteral("11111111-2222-3333-4444-666666666666");
    const QString resource = QStringLiteral("doc:") + id;
    collab::net::MemLink::Pair pair = collab::net::MemLink::createPair(QByteArray(32, 's'), QByteArray(32, 'w'), nullptr);
    auto tell = [end = pair.a](const char *type, const QJsonObject &body) { end->send(collab::net::Frame::json(collab::local::msg(type, body))); };
    auto state = [&](bool mine) {
        return QJsonObject{{"uuid", uuid}, {"ready", true}, {"state", 1}, {"mine", mine ? QJsonArray{resource} : QJsonArray()}};
    };
    int asked = 0, submitted = 0;
    bool free = false; // (the other device's lock is there, or given up)
    QObject::connect(pair.a, &collab::net::Link::frameReceived, pair.a, [&](const collab::net::Frame &f) {
        bool ok = false;
        const QJsonObject o = f.kind == collab::net::Frame::Json ? f.object(&ok) : QJsonObject();
        if (!ok)
            return;
        if (collab::local::typeOf(o) == QLatin1String(collab::local::ATTACH)) {
            QJsonObject a = state(true);
            a.insert(QStringLiteral("re"), o.value(QStringLiteral("id")));
            a.insert(QStringLiteral("ok"), true);
            tell(collab::local::ATTACHED, a);
        } else if (collab::local::typeOf(o) == QLatin1String(collab::local::SUBMIT)) {
            ++submitted;
            tell(collab::local::SUBMITTED, {{"re", o.value(QStringLiteral("id"))}, {"ok", true}, {"opId", QStringLiteral("op-%1").arg(submitted)}});
        } else if (collab::local::typeOf(o) == QLatin1String(collab::local::LOCK)) {
            ++asked;
            if (free)
                tell(collab::local::STATE, state(true));
            tell(collab::local::LOCK_EVT, {{"uuid", uuid}, {"kind", free ? "granted" : "denied"}, {"resource", resource},
                                           {"holder", free ? "" : "Laptop"}, {"reason", ""}});
        }
    });
    auto *client = new collab::ServiceClient(pair.b);
    const bool attached = client->attach(folder, false).ok;
    QString err;
    auto p = Project::open(folder, &err, client->follower());
    check(attached && p, QStringLiteral("(a window takes a shared project)"), err);
    if (!attached || !p)
        return;
    {
        MainWindow w;
        LiveSyncGlue glue(&w, client);
        glue.begin(p.get());
        TextEditor ed;
        ed.resize(500, 300);
        ed.setProjectDocument(p.get(), p->item(id), p->docs()->text(id));
        ed.show();
        settle(100);
        ed.moveCursor(QTextCursor::End);
        QTest::keyClicks(&ed, QStringLiteral(" Before."));
        const QString before = ed.toPlainText();
        check(before.endsWith(QLatin1String(" Before.")) && asked == 0, QStringLiteral("(it holds the document and types)"), before);
        tell(collab::local::STATE, state(false));
        tell(collab::local::LOCK_EVT, {{"uuid", uuid}, {"kind", "revoked"}, {"resource", resource}, {"reason", "takeover"}});
        settle(300);
        QTest::keyClicks(&ed, QStringLiteral(" After"));
        settle(300);
        const int first = asked;
        check(first >= 1 && !TextEditor::holdsKeys(p.get(), id), QStringLiteral("keys typed right after the takeover are refused at once, they do not wait"),
              QStringLiteral("asked %1 times").arg(first));
        free = true; // (the new writer pauses: its token is given up)
        settle(1500);
        check(asked == first && ed.toPlainText() == before,
              QStringLiteral("... and the window does not ask for the document again by itself when the new writer pauses"),
              QStringLiteral("asked %1 times, the text ends \"%2\"").arg(asked).arg(ed.toPlainText().right(20)));
        QTest::keyClicks(&ed, QStringLiteral(" Later"));
        check(waitFor([&] { return ed.toPlainText() == before + QLatin1String(" Later"); }, 3000),
              QStringLiteral("a key typed once the document is free gets it, as always"), ed.toPlainText().right(20));
        // (the lock came back: a refusal later is judged by what the other writer does, as before)
        free = false;
        tell(collab::local::STATE, state(false));
        settle(100);
        const int sofar = asked;
        QTest::keyClicks(&ed, QStringLiteral("x"));
        check(waitFor([&] { return asked >= sofar + 2; }, 4000) && TextEditor::holdsKeys(p.get(), id), QStringLiteral("a refusal without a takeover while the other is quiet is asked again, as before"),
              QStringLiteral("asked %1 times").arg(asked - sofar));
        free = true;
        waitFor([&] { return !TextEditor::holdsKeys(p.get(), id); }, 3000);
        tell(collab::local::STATE, state(false)); // (the locks are given up)
        settle(100);
        ed.setProjectDocument(nullptr, nullptr, nullptr);
        glue.end();
        p.reset();
    }
    delete pair.a;
}

// ------------------------------------------------------------------ 248
static void annotationOnPaper()
{
    std::printf("== 248: an inline annotation's red on the editor's paper\n");
    auto ratio = [](const QColor &a, const QColor &b) { return theme::contrastRatio(a, b); };
    const QPalette before = QApplication::palette();
    QPalette dark = before;
    dark.setColor(QPalette::Base, QColor(30, 30, 30));
    QApplication::setPalette(dark);
    text::setNotePaper(QColor(QStringLiteral("#fee4a6"))); // a light project in the dark program
    QTextCharFormat cf = text::noteFormat(NoteKind::InlineAnnotation, QStringLiteral("n1"));
    const QColor ink = cf.foreground().color();
    const QColor behind = cf.background().color();
    const QColor paper(QStringLiteral("#fee4a6"));
    const double a = behind.alphaF();
    const QColor mark = QColor::fromRgbF(paper.redF() * (1 - a) + behind.redF() * a, paper.greenF() * (1 - a) + behind.greenF() * a,
                                         paper.blueF() * (1 - a) + behind.blueF() * a);
    check(ratio(ink, mark) >= 4.5, QStringLiteral("the red is read against the light paper: at least 4.5 : 1 (it was 1.77 : 1)"),
          QStringLiteral("%1 on %2: %3").arg(ink.name(), mark.name()).arg(ratio(ink, mark), 0, 'f', 2));
    text::setNotePaper(QColor(QStringLiteral("#1f2225"))); // a dark paper
    const QColor inkDark = text::noteFormat(NoteKind::InlineAnnotation, QStringLiteral("n2")).foreground().color();
    check(ratio(inkDark, QColor(QStringLiteral("#1f2225"))) >= 4.5, QStringLiteral("... and on a dark paper it is made lighter, as before"),
          inkDark.name());
    text::setNotePaper(QColor());
    QApplication::setPalette(before);
    // the theme sets the paper
    AppSettings &s = AppSettings::instance();
    const QString was = s.theme;
    s.theme = QStringLiteral("dark");
    theme::apply();
    check(text::notePaper() == theme::color(theme::Role::EditorPaper), QStringLiteral("theme::apply hands the editor's paper on"),
          text::notePaper().name());
    s.theme = was;
    theme::apply();
}

// ------------------------------------------------------------------ 249
static void toolbarEdges()
{
    std::printf("== 249: toolbars at the left and right edges, kept per computer\n");
    using namespace barplaces;
    const Places standard = fromRows({{QStringLiteral("a"), QStringLiteral("b")}, {QStringLiteral("c")}});
    Places p = standard;
    Target t;
    t.valid = true;
    t.edge = Left;
    t.newRow = true;
    p = moved(p, QStringLiteral("b"), t);
    check(p.left.size() == 1 && p.left.first().first().name == QLatin1String("b") && find(p, QStringLiteral("b")).edge == Left,
          QStringLiteral("a toolbar goes into a column of its own at the left edge"), describe(p));
    t.edge = Right;
    p = moved(p, QStringLiteral("c"), t);
    check(p.right.size() == 1 && p.top.size() == 1 && find(p, QStringLiteral("c")).edge == Right,
          QStringLiteral("another one to the right edge; the row it left goes"), describe(p));
    p.left[0][0].lead = 300;
    const QStringList text = toText(p);
    check(text.contains(QStringLiteral("left|b:300")) && normalized(fromText(text), standard).left.first().first().lead == 300,
          QStringLiteral("written as left|... and right|...; a column keeps the toolbar's top (0.106.0, item 254)"), text.join(QLatin1String(" / ")));
    check(normalized(fromText(text), standard) == normalized(p, standard), QStringLiteral("read back, the same places"));
    Places old = fromText({QStringLiteral("top|a:0 b:0"), QStringLiteral("sideways|c:0")});
    check(normalized(old, standard).top.size() == 2 && find(normalized(old, standard), QStringLiteral("c")).edge == Top,
          QStringLiteral("a line that is not known is left out and its toolbar gets its standard place"));

    // in a window
    QMainWindow w;
    w.resize(900, 500);
    w.setCentralWidget(new QWidget);
    QList<GripBar *> bars;
    for (const char *n : {"a", "b", "c"}) {
        auto *bar = new GripBar(QLatin1String(n), &w);
        bar->setObjectName(QLatin1String(n));
        bar->setMovable(true);
        bar->setFloatable(false);
        bar->setAllowedAreas(Qt::AllToolBarAreas);
        for (int i = 0; i < 3; ++i)
            bar->addAction(QIcon::fromTheme(QStringLiteral("document-new")), QStringLiteral("x"));
        bars << bar;
    }
    QSettings().remove(QStringLiteral("window"));
    BarDock dock(&w, bars, {{QStringLiteral("a"), QStringLiteral("b")}, {QStringLiteral("c")}});
    dock.load();
    w.show();
    settle(200);
    dock.putAt(QStringLiteral("b"), Left);
    dock.putAt(QStringLiteral("c"), Right);
    settle(200);
    check(w.toolBarArea(bars[1]) == Qt::LeftToolBarArea && w.toolBarArea(bars[2]) == Qt::RightToolBarArea && bars[1]->orientation() == Qt::Vertical,
          QStringLiteral("Place This Toolbar: the toolbar stands upright at the left (and another at the right) edge"));
    check(bars[1]->geometry().left() < w.centralWidget()->geometry().left() && bars[2]->geometry().left() > w.centralWidget()->geometry().right(),
          QStringLiteral("... beside the window's middle part"));
    shot(&w, QStringLiteral("02-toolbars-at-the-edges"));
    QSettings s;
    const QStringList mine = s.value(BarDock::computerKey()).toStringList();
    check(mine.contains(QStringLiteral("left|b:0")) && mine.contains(QStringLiteral("right|c:0")) && s.value(QStringLiteral("window/barRows")).toStringList() == mine,
          QStringLiteral("the places are kept for this computer (and as the last ones written)"), mine.join(QLatin1String(" / ")));
    check(dock.placesOfWindow() == dock.places(), QStringLiteral("the window shows the places the dock keeps"), describe(dock.placesOfWindow()));
    // another computer's places in the settings (a profile synced between two computers): this computer keeps its own
    s.setValue(QStringLiteral("window/barRows"), QStringList{QStringLiteral("top|a:0 b:0 c:0")});
    s.setValue(QStringLiteral("window/barPlacesOf/other-computer/rows"), QStringList{QStringLiteral("top|a:0 b:0 c:0")});
    dock.load();
    settle(100);
    check(w.toolBarArea(bars[1]) == Qt::LeftToolBarArea, QStringLiteral("load(): this computer's own places come first"));
    s.remove(BarDock::computerKey());
    dock.load();
    settle(100);
    check(w.toolBarArea(bars[1]) == Qt::TopToolBarArea && s.contains(BarDock::computerKey()),
          QStringLiteral("a computer without places of its own starts from the last ones written, and keeps them as its own"));
    // a profile written here keeps the other computer's places that are in its file
    QString err;
    const QString name = QStringLiteral("Two Computers");
    profiles::createFromCurrent(name, &err);
    QString file;
    for (const QFileInfo &fi : QDir(profiles::userDir()).entryInfoList({QStringLiteral("*.qbprofile")}, QDir::Files))
        if (QSettings(fi.absoluteFilePath(), QSettings::IniFormat).value(QStringLiteral("profile/name")).toString() == name)
            file = fi.absoluteFilePath();
    check(!file.isEmpty(), QStringLiteral("(the profile's file is there)"), err);
    {
        QSettings f(file, QSettings::IniFormat);
        f.setValue(QStringLiteral("window/barPlacesOf/third-computer/rows"), QStringList{QStringLiteral("top|c:0 b:0 a:0")});
        f.sync();
    }
    profiles::saveActive(&err);
    QSettings f(file, QSettings::IniFormat);
    check(f.value(QStringLiteral("window/barPlacesOf/third-computer/rows")).toStringList() == QStringList{QStringLiteral("top|c:0 b:0 a:0")}
              && f.contains(QStringLiteral("window/barPlacesOf/") + profiles::computerId() + QStringLiteral("/rows")),
          QStringLiteral("saving a profile keeps another computer's places that its file holds, beside this computer's"), err);
    profiles::switchTo(profiles::defaultName());
    profiles::remove(name, &err);
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);   // (Windows 0.106.0: MSVC refuses a line buffer of size 0 and ends the program, 0xC0000409)
    QTemporaryDir tmp;
    const QString home = tmp.path() + QLatin1String("/h");
    QDir().mkpath(home);
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + QLatin1String("/.config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home + QLatin1String("/.local/share")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home + QLatin1String("/.cache")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_KEYBOARD_LAYOUT", "us");
    QCoreApplication::setOrganizationName(QStringLiteral("Quillbinder"));
    QCoreApplication::setApplicationName(QStringLiteral("Quillbinder"));
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.save();
    theme::apply();
    coopArithmetic();
    coopDocument(tmp.path());
    coopMarks(tmp.path());
    coopWindow(tmp.path());
    ownChangeRepeated(tmp.path());
    keysAfterTakeover(tmp.path());
    annotationOnPaper();
    toolbarEdges();
    std::printf("%d failure(s)\n", failures);
    return failures;
}
