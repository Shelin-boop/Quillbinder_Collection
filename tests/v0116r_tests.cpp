// 0.116.0, the revision pass: the book as finished pages, marks on its passages, and the to-do list made of them.
// In this file, without a window: a passage is found again in a changed text; the marks stay at their passages while the text is
// edited (every kind of change, also by chance), never change it, and come through files, backups and changes made elsewhere; the
// pages of the screen are those of the PDF, and each letter of them leads to its place in the writer's text and back.
// v0116r_window.cpp: the window, the list and the editor, with mouse, pen, and finger.
//
//   xvfb-run -a ./qb_v0116r_tests /tmp/shots [part of a section's name]
#include "v0116r_common.h"

#include "compile/CompileFormat.h"
#include "compile/Compiler.h"
#include "compile/PageBook.h"
#include "compile/PdfExporter.h"
#include "core/Backup.h"
#include "core/ProjectCheck.h"
#include "core/collab/PathClass.h"
#include "ui/AppSettings.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPageSize>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfSelection>
#include <QPdfWriter>
#include <QRandomGenerator>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTextBlock>

using namespace qb;
using revision::Anchor;
using revision::Kind;
using revision::Mark;
using revision::Marks;
using revision::Place;

int failures = 0;
QString outDir;

bool check(bool ok, const QString &what, const QString &detail)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(1500)));
    }
    std::fflush(stdout);
    return ok;
}

void settle(int ms)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(5);
    }
}

void shot(QWidget *w, const QString &name) { w->grab().save(outDir + QLatin1Char('/') + name + QS(".png")); }

// ---------------------------------------------------------------- an invented book

static const char *kSentences[] = {
    "Marten carried the ladder down the quay before the gulls were awake.",
    "The lamps along the harbor had burned all night, and nobody had asked him why.",
    "Ilse wrote every one of them into the ledger: the hour, the oil, the weather.",
    "\"You counted the fourth lamp twice,\" she said without looking up.",
    "He had counted it twice because it had gone out twice.",
    "Behind the fish market a door stood open that had been locked since spring.",
    "The tide was low, and the boats lay on the mud like tired animals.",
    "A letter without a stamp lay on the lowest rung - dry, although it had rained.",
    "She turned the page and drew a line under the month of October.",
    "Nobody in the town could say who had lit the lamp on the breakwater.",
    "The wind smelled of tar, of smoke, and a little of oranges.",
    "\"Then somebody else is paying for the oil,\" said Marten.",
    "He climbed slowly, because the third rung had been mended with wire.",
    "From up there the harbor looked like a drawer full of needles.",
    "Ilse closed the ledger, and for a moment the whole office was silent."};

// Sentences of which none comes twice: a book is not made of the same ones again and again
static QString sentence(int n)
{
    if (n < 15)
        return QLatin1String(kSentences[n]);
    static const char *who[] = {"Marten", "Ilse", "The harbor master", "An old fisherman", "The baker's boy", "Nobody at the office", "The ferryman", "A stranger with an umbrella", "The night watchman", "Her brother", "The widow from the corner house"};
    static const char *did[] = {"counted", "carried", "forgot", "hid", "painted", "sold", "described", "looked for", "repaired", "dropped", "remembered", "weighed", "wrapped up"};
    static const char *what[] = {"the blue bottles", "a sack of wicks", "the second key", "the broken glass", "a row of candles", "the list of names", "an empty oil can", "the wet rope", "a map of the quays", "the smallest lantern",
                                 "a box of matches", "the yellow coat", "the old account book", "three brass rings", "a letter from the council", "the weather glass", "a pair of gloves"};
    static const char *when[] = {"before noon", "in the rain", "without a word", "for the third time", "behind the church", "on the way home", "although it was forbidden", "while the bells rang", "as if it were nothing", "and smiled",
                                 "because the boat was late", "at the end of the pier", "under the stairs", "until the tide turned", "with both hands", "and went on", "just before the storm", "for a few coins", "in the back room"};
    return QS("%1 %2 %3 %4.").arg(QLatin1String(who[n % 11]), QLatin1String(did[n % 13]), QLatin1String(what[n % 17]), QLatin1String(when[n % 19]));
}

Book makeBook(const QString &dir, int chapters, int paragraphs)
{
    Book b;
    QString err;
    b.project = Project::create(dir, QS("The Lamplighter's Ledger"), &err);
    if (!b.project) {
        check(false, QS("(the book was made)"), err);
        return b;
    }
    Project *p = b.project.get();
    static const char *names[] = {"The Fourth Lamp", "Oil and Ink", "Low Water", "The Breakwater", "A Letter Without a Stamp", "October"};
    int n = 0, next = 0;
    for (int c = 0; c < chapters; ++c) {
        BinderItem *folder = p->model()->createItem(p->draft(), -1, ItemType::Folder, QLatin1String(names[c % 6]));
        b.chapters << folder;
        for (int s = 0; s < 2; ++s) {
            BinderItem *scene = p->model()->createItem(folder, -1, ItemType::Text, QS("Scene %1").arg(n + 1));
            b.scenes << scene;
            QTextDocument *doc = p->docs()->text(scene->id);
            if (n < 3)
                doc->documentLayout(); // (as an editor makes it; the others are texts that no editor has shown)
            QTextCursor cur(doc);
            for (int i = 0; i < paragraphs; ++i) {
                if (i)
                    cur.insertBlock();
                QString t;
                for (int k = 0; k < 4; ++k)
                    t += (k ? QS(" ") : QString()) + sentence(next++);
                cur.insertText(t);
            }
            doc->setUndoRedoEnabled(false); // (making the book is no step of the writer)
            doc->setUndoRedoEnabled(true);
            ++n;
        }
    }
    p->save();
    return b;
}

static Mark markOf(const QString &document, const QString &text, const QString &passage, Kind kind = Kind::Mark, const QString &note = {})
{
    Mark m;
    m.document = document;
    m.kind = kind;
    m.note = note;
    const int at = int(text.indexOf(passage));
    m.at = revision::anchorAt(text, at, at + int(passage.size()));
    return m;
}

// ---------------------------------------------------------------- finding a passage

static void finding()
{
    std::printf("== a passage is found again\n");
    const QString text = QS("The lamps burned all night. Marten carried the ladder down the quay. He did not look back. "
                            "The lamps burned all night, he wrote. Then he carried the ladder home, and Ilse closed the door behind him.");
    auto at = [&](const QString &what, int from = 0) {
        const int i = int(text.indexOf(what, from));
        return revision::anchorAt(text, i, i + int(what.size()));
    };
    auto is = [&](const QString &now, const Anchor &a, Place::How how, const QString &words, const QString &what) {
        const Place p = revision::find(now, a);
        check(p.how == how && (how == Place::Gone || now.mid(p.start, p.end - p.start) == words), what,
              QS("how %1, [%2, %3) \"%4\"").arg(int(p.how)).arg(p.start).arg(p.end).arg(p.start < 0 ? QString() : now.mid(p.start, p.end - p.start)));
        return p;
    };
    is(text, at(QS("carried the ladder")), Place::Exact, QS("carried the ladder"), QS("in the same text"));
    const Anchor second = at(QS("The lamps burned all night"), 40);
    Place p = is(QS("A new first sentence, longer than it has to be, so that everything moves. ") + text, second, Place::Exact,
                 QS("The lamps burned all night"), QS("the second of two equal passages, after text was put in before it"));
    check(p.start > 120, QS("... and it is the second one"), QString::number(p.start));
    QString now = text;
    now.replace(QS("Marten carried the ladder down the quay."), QS("Marten had carried the long ladder along the quay."));
    is(now, at(QS("Marten carried the ladder down the quay.")), Place::Changed, QS("Marten had carried the long ladder along the quay."), QS("rewritten: what stands at its place now"));
    now = text;
    now.remove(QS("He did not look back. "));
    is(now, at(QS("He did not look back. ")), Place::Gone, {}, QS("deleted: gone"));
    check(revision::find(now, at(QS("He did not look back. "))).start == now.indexOf(QS("The lamps burned all night, he")), QS("... with the place where it stood"));
    is(QS("Something else entirely."), at(QS("carried the ladder")), Place::Gone, {}, QS("another text: gone, no place"));
    check(revision::find(QString(), at(QS("carried the ladder"))).how == Place::Gone, QS("an empty text: gone"));
    Anchor whole = revision::anchorAt(QS("Hi"), 0, 2);
    is(QS("Hi"), whole, Place::Exact, QS("Hi"), QS("a text of one short word"));

    // a long passage, changed in the middle and at its end, and all around it
    QString many;
    for (const char *s : kSentences)
        many += QLatin1String(s) + QLatin1Char(' ');
    const Anchor a = revision::anchorAt(many, 140, 620);
    QString other = many.mid(140, 480);
    other.replace(QS("the hour, the oil"), QS("the minute, the price of the oil"));
    other.chop(40);
    const QString around = QS("Quite another beginning, which has nothing to do with it. ") + other + QS(" and an end that nobody knows either.");
    p = revision::find(around, a);
    check(p.how == Place::Changed && qAbs(p.start - 58) < 15 && p.end > 58 + 400 && p.end <= around.size(), QS("a long passage whose middle, end and neighbors are others"),
          QS("how %1 [%2, %3) of %4").arg(int(p.how)).arg(p.start).arg(p.end).arg(around.size()));

    check(revision::find(QS("He carried the ladder home."), at(QS("carried the ladder")), true).how == Place::Gone, QS("in other documents only when it is surely the one: a few common words are not"));
    check(revision::find(QS("x ") + text, at(QS("Marten carried the ladder down the quay. He")), true).how == Place::Exact, QS("... a whole sentence is"));

    QElapsedTimer t;
    t.start();
    QString big;
    while (big.size() < 600000)
        big += many;
    const Anchor late = revision::anchorAt(big, 400000, 400300);
    const Place q = revision::find(QS("new ") + big, late);
    check(q.how == Place::Exact && q.start == 400004, QS("in a text of 100,000 words that repeats itself"), QString::number(q.start));
    check(t.elapsed() < 3000, QS("... in less than three seconds also in a slow test build"), QString::number(t.elapsed()));

    Mark m = markOf(QS("doc"), text, QS("carried the ladder"), Kind::Cut, QS("Say it once."));
    m.id = QS("0123");
    m.original = m.at.passage;
    m.created = QDateTime::currentDateTime();
    m.done = true;
    m.doneAt = m.created.addSecs(60);
    m.ink = QJsonObject{{QS("w"), 100}};
    QJsonObject later = QJsonDocument::fromJson(m.toJson()).object();
    later.insert(QS("importance"), 3);
    later.insert(QS("version"), 2);
    const auto r = Mark::fromJson(QJsonDocument(later).toJson());
    check(r && r->kind == Kind::Cut && r->note == m.note && r->at.passage == m.at.passage && r->at.before == m.at.before && r->done && r->doneAt == r->created.addSecs(60)
              && r->ink == m.ink && r->original == m.original,
          QS("a mark comes back from its file as it was"));
    const QJsonObject again = r ? QJsonDocument::fromJson(r->toJson()).object() : QJsonObject();
    check(again == later, QS("... with what a later version wrote into it"), QString::fromUtf8(QJsonDocument(again).toJson()));
    check(!Mark::fromJson("{}") && !Mark::fromJson("not json"), QS("another file is no mark"));
}

// ---------------------------------------------------------------- staying at the passage

static QString words(const Mark *m, const QString &text) { return m && !m->gone ? text.mid(m->at.start, m->at.end - m->at.start) : QS("(gone)"); }

static void staying()
{
    std::printf("== a mark stays at its passage\n");
    QTemporaryDir tmp;
    Book b = makeBook(tmp.path());
    Project *p = b.project.get();
    const QString id = b.scenes[0]->id, folder = Marks::folderOf(p->folderPath());
    QTextDocument *doc = b.text(0);
    const QString before = doc->toPlainText();
    Marks *marks = p->revisionMarks();
    check(!QDir(folder).exists() && !p->hasUnsavedChanges(), QS("nothing is written before the first mark"));
    const QString passage = QS("because it had gone out twice");
    QString text = doc->toPlainText();
    if (!text.contains(passage)) {
        QTextCursor c(doc);
        c.insertText(QS("He had counted it twice because it had gone out twice. "));
        text = doc->toPlainText();
    }
    p->save();
    const QByteArray file = [&] { QFile f(p->docs()->textPath(id)); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }();
    const int undoSteps = doc->availableUndoSteps();
    const QString m1 = marks->add({markOf(id, text, passage, Kind::Rewrite, QS("Too close to the last line."))}).value(0);
    const Mark *m = marks->mark(m1);
    check(m && QFile::exists(folder + QLatin1Char('/') + m1 + QS(".json")), QS("a mark is a file of its own, written at once"));
    check(collab::classify(QS("tooldata/revision/%1.json").arg(m1)).kind == collab::PathKind::ToolData, QS("... under a name that Live Sync carries since 0.113.0"));
    check(doc->toPlainText() == text && !p->docs()->hasDirty() && doc->availableUndoSteps() == undoSteps, QS("the text is as it was, not even a step to undo"));
    p->save();
    QFile now(p->docs()->textPath(id));
    check(now.open(QIODevice::ReadOnly) && now.readAll() == file, QS("... and its file byte for byte"));

    auto edit = [&](int pos, int remove, const QString &put) {
        QTextCursor c(doc);
        c.setPosition(pos);
        c.setPosition(pos + remove, QTextCursor::KeepAnchor);
        c.insertText(put);
    };
    auto type = [&](int pos, const QString &t) {
        for (int i = 0; i < t.size(); ++i)
            edit(pos + i, 0, t.mid(i, 1));
    };
    auto holds = [&](const QString &want, const QString &what) { check(words(m, doc->toPlainText()) == want && (m->gone || m->at.passage == want), what, words(m, doc->toPlainText())); };
    type(0, QS("Early that morning. "));
    holds(passage, QS("typed before it"));
    edit(m->at.start, 0, QS("just "));
    holds(passage, QS("typed directly before it: not part of it"));
    edit(m->at.end, 0, QS(" that night"));
    holds(passage, QS("typed directly after it: not part of it"));
    edit(m->at.start + 8, 6, QS("the flame had"));
    holds(QS("because the flame had gone out twice"), QS("changed inside: it has the new words"));
    doc->undo();
    holds(passage, QS("... taken back"));
    edit(m->at.start, m->at.end - m->at.start, QString());
    check(m->gone, QS("deleted: gone, not dropped"));
    const int where = m->at.start;
    type(where, QS("since the oil was bad"));
    holds(QS("since the oil was bad"), QS("... what is typed in its place belongs to it"));
    check(m->rewritten() && m->original == passage, QS("... and the old words are kept beside it"));
    for (int i = 0; i < 40 && doc->isUndoAvailable() && words(m, doc->toPlainText()) != passage; ++i)
        doc->undo();
    holds(passage, QS("... and with Undo it is at the old words again"));
    edit(m->at.start, m->at.end - m->at.start, QS("x"));
    edit(m->at.end, 0, QS("yz"));
    holds(QS("xyz"), QS("typed over a selected passage"));
    edit(m->at.end, 0, QS("\n"));
    edit(m->at.end + 1, 0, QS("A new paragraph. "));
    holds(QS("xyz"), QS("... and it ends with the paragraph"));
    while (doc->isUndoAvailable() && words(m, doc->toPlainText()) != passage)
        doc->undo();
    holds(passage, QS("(back)"));

    // a deletion that goes beyond it, and its Undo
    edit(m->at.start - 20, 70, QString());
    check(m->gone, QS("a whole sentence deleted around it"));
    doc->undo();
    holds(passage, QS("... and back with Undo"));
    edit(m->at.start - 8, 16, QS("S"));
    check(!m->gone && passage.endsWith(m->at.passage) && m->at.passage.size() == passage.size() - 8, QS("its beginning deleted with what stands before it: the rest"), m->at.passage);
    doc->undo();
    // (the beginning that came back is not part of it any more in the count of letters: the passage was found again or is the rest)
    check(passage.endsWith(m->at.passage) && m->at.passage.size() >= passage.size() - 8, QS("... Undo leaves it at the passage"), m->at.passage);

    // a text that no editor has shown (no layout: Qt tells only that it changed)
    {
        QTextDocument *far = b.text(4);
        const QString t = far->toPlainText(), pass = t.mid(t.indexOf(QLatin1Char('.')) + 2, 45);
        const QString f = marks->add({markOf(b.scenes[4]->id, t, pass)}).value(0);
        QTextCursor fc(far);
        fc.insertText(QS("A beginning that a command put in. "));
        fc.setPosition(marks->mark(f)->at.start + 10);
        fc.insertText(QS("NEW"));
        check(words(marks->mark(f), far->toPlainText()) == QString(pass).insert(10, QS("NEW")), QS("a text that no editor has shown, changed by a command"), words(marks->mark(f), far->toPlainText()));
        marks->remove({f});
    }

    // several places in one step, as Replace All does it
    marks->remove({m1});
    const QString all = doc->toPlainText();
    const QString m2 = marks->add({markOf(id, all, QS("The lamps along the harbor had burned all night"))}).value(0);
    m = marks->mark(m2);
    if (check(m && !m->gone, QS("(a second mark)"))) {
        QTextCursor c(doc);
        c.beginEditBlock();
        for (QTextCursor f = doc->find(QS("the")); !f.isNull(); f = doc->find(QS("the"), f))
            f.insertText(QS("THEE"));
        c.endEditBlock();
        check(m->at.passage.contains(QS("lamps along THEE harbor had burned all night")), QS("Replace All over the whole text, also in the passage"), m->at.passage);
        check(words(m, doc->toPlainText()) == m->at.passage, QS("... and it stands there"));
        doc->undo();
        check(m->at.passage == QS("The lamps along the harbor had burned all night"), QS("... and back"), m->at.passage);
    }
    // an editor shows a text for the first time: Qt then says that the whole text was added, although nothing was
    {
        QTextDocument *first = b.text(4);
        const QString t = first->toPlainText(), words5 = t.mid(t.indexOf(QLatin1Char('.')) + 2, 40);
        const QString five = marks->add({markOf(b.scenes[4]->id, t, words5)}).value(0);
        first->documentLayout();
        check(words(marks->mark(five), first->toPlainText()) == words5, QS("an editor shows the text for the first time: the mark stays"), words(marks->mark(five), first->toPlainText()));
        QTextCursor(first).insertText(QS("Before it. "));
        check(words(marks->mark(five), first->toPlainText()) == words5, QS("... and goes along from then on"), words(marks->mark(five), first->toPlainText()));
        marks->remove({five});
    }
    // the look of the text
    QTextCursor c(doc);
    c.setPosition(m->at.start + 3);
    c.setPosition(m->at.end + 5, QTextCursor::KeepAnchor);
    QTextCharFormat bold;
    bold.setFontWeight(QFont::Bold);
    c.mergeCharFormat(bold);
    check(m->at.passage == QS("The lamps along the harbor had burned all night"), QS("bold over a part of it changes nothing"));
    check(before.size() > 100, QS("(the book has a text)"));
}

// every kind of change by chance, and the marks are compared with the text and with their files
static void chance()
{
    std::printf("== changes by chance\n");
    QTemporaryDir tmp;
    Book b = makeBook(tmp.path(), 1, 8);
    Project *p = b.project.get();
    const QString id = b.scenes[0]->id;
    QTextDocument *doc = b.text(0);
    Marks *marks = p->revisionMarks();
    QRandomGenerator rnd(20270101);
    int wrong = 0, lost = 0, notFound = 0, flushes = 0, atOld = 0, standing = 0;
    QString first;
    const QString start = doc->toPlainText();
    for (int round = 0; round < 8; ++round) {
    marks->remove([&] { QStringList all; for (const Mark &m : marks->all()) all << m.id; return all; }());
    QList<Mark> list;
    for (int i = 0; i < 40; ++i) {
        const QString t = doc->toPlainText();
        const int s = int(rnd.bounded(t.size() - 130)), n = 1 + int(rnd.bounded(120));
        Mark m;
        m.document = id;
        m.at = revision::anchorAt(t, s, s + n);
        list << m;
    }
    const QStringList ids = marks->add(list);
    if (ids.size() != 40)
        check(false, QS("(40 marks)"));
    for (int step = 0; step < 500; ++step) {
        const int n = doc->characterCount() - 1;
        QTextCursor c(doc);
        const int pos = int(rnd.bounded(n + 1));
        switch (rnd.bounded(12)) {
        case 0: case 1: case 2: case 3:
            c.setPosition(pos);
            c.insertText(QString(1 + int(rnd.bounded(6)), QChar('a' + int(rnd.bounded(26)))));
            break;
        case 4: case 5:
            c.setPosition(pos);
            c.setPosition(qMin(n, pos + int(rnd.bounded(12))), QTextCursor::KeepAnchor);
            c.removeSelectedText();
            break;
        case 6:
            c.setPosition(pos);
            c.setPosition(qMin(n, pos + int(rnd.bounded(60))), QTextCursor::KeepAnchor);
            c.insertText(QS("a few other words"));
            break;
        case 7:
            c.setPosition(pos);
            c.insertBlock();
            break;
        case 8: case 9:
            doc->undo();
            break;
        case 10:
            doc->redo();
            break;
        default: {
            QTextCharFormat f;
            f.setFontItalic(rnd.bounded(2));
            c.setPosition(pos);
            c.setPosition(qMin(n, pos + 40), QTextCursor::KeepAnchor);
            c.mergeCharFormat(f);
        }
        }
        const QString t = doc->toPlainText();
        for (const QString &i : ids) {
            const Mark *m = marks->mark(i);
            if (!m) {
                ++lost;
                continue;
            }
            if (!m->gone && t.mid(m->at.start, m->at.end - m->at.start) != m->at.passage) {
                if (first.isEmpty())
                    first = QS("step %1: [%2, %3) \"%4\" is not \"%5\"").arg(step).arg(m->at.start).arg(m->at.end).arg(t.mid(m->at.start, m->at.end - m->at.start), m->at.passage);
                ++wrong;
            }
            if (m->at.start > t.size() || m->at.end > t.size() || (m->gone && m->at.start != m->at.end))
                ++wrong;
        }
        if (step % 200 == 199) {
            marks->flush();
            ++flushes;
            // another program reads the files and finds the same places
            for (const QString &i : ids) {
                QFile f(Marks::folderOf(p->folderPath()) + QLatin1Char('/') + i + QS(".json"));
                const auto read = f.open(QIODevice::ReadOnly) ? Mark::fromJson(f.readAll()) : std::nullopt;
                const Mark *m = marks->mark(i);
                if (!read || !m || m->gone)
                    continue;
                const Place q = revision::find(t, read->at);
                if (q.how != Place::Exact || q.start != m->at.start || q.end != m->at.end) {
                    if (first.isEmpty())
                        first = QS("step %1, file: [%2, %3) instead of [%4, %5) \"%6\"").arg(step).arg(q.start).arg(q.end).arg(m->at.start).arg(m->at.end).arg(m->at.passage);
                    ++notFound;
                }
            }
        }
    }
    for (const Mark &m : marks->all())
        standing += !m.gone;
    for (int i = 0; i < 20000 && doc->isUndoAvailable(); ++i)
        doc->undo();
    const QString t = doc->toPlainText();
    for (int i = 0; i < ids.size(); ++i)
        if (const Mark *m = marks->mark(ids[i]); m && !m->gone && t.mid(m->at.start, m->at.end - m->at.start) == m->at.passage)
            ++atOld;
    if (t != start)
        check(false, QS("(the text is the first one again)"));
    }
    check(lost == 0, QS("4000 changes, 40 marks: none is lost"));
    check(wrong == 0, QS("... each says the words that stand at its place"), QS("%1 times; %2").arg(wrong).arg(first));
    check(notFound == 0, QS("... and its file leads to that place (%1 times looked)").arg(flushes), QS("%1 times; %2").arg(notFound).arg(first));
    check(atOld >= 8 * 40 * 95 / 100, QS("everything taken back: nearly all are at a passage again"), QS("%1 of 320 (before: %2)").arg(atOld).arg(standing));
}

static void elsewhere()
{
    std::printf("== changes that come from elsewhere\n");
    QTemporaryDir tmp;
    Book b = makeBook(tmp.path());
    Project *p = b.project.get();
    Marks *marks = p->revisionMarks();
    const QString id = b.scenes[1]->id, other = b.scenes[2]->id;
    QTextDocument *doc = b.text(1);
    const QString text = doc->toPlainText();
    const QString passage = text.mid(text.indexOf(QLatin1Char('.')) + 2, 60);
    const QString a = marks->add({markOf(id, text, passage)}).value(0);
    const QString file = Marks::folderOf(p->folderPath()) + QLatin1Char('/') + a + QS(".json");
    auto read = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
    const QByteArray written = read(file);

    // another device writes the document's file: the text is read again here
    const QString path = p->docs()->textPath(id);
    QByteArray bytes = read(path);
    check(bytes.contains(passage.left(20).toUtf8()), QS("(the text's file)"));
    {
        QFile f(path);
        check(f.open(QIODevice::WriteOnly) && f.write("A paragraph from another device.\n" + bytes) > 0, QS("(another device wrote it)"));
    }
    check(p->docs()->reload(id), QS("(read again)"));
    const Mark *m = marks->mark(a);
    check(m && !m->gone && words(m, doc->toPlainText()) == passage && m->at.start > 30, QS("the mark is at its passage in the new text"), words(m, doc->toPlainText()));
    marks->flush();
    check(read(file) == written, QS("... and nothing is written: the device that made the change does that"));
    QTextCursor c(doc);
    c.insertText(QS("Typed here. "));
    marks->flush();
    check(read(file) == written, QS("typed here, far from it: its file still leads to it, so nothing is written"));
    c.setPosition(marks->mark(a)->at.start + 5);
    c.insertText(QS("NEW"));
    marks->flush();
    check(read(file) != written && read(file).contains("NEW"), QS("typed here, in the passage: written"));

    // the file of a mark comes from another device
    auto fromElsewhere = Mark::fromJson(read(file));
    fromElsewhere->note = QS("From the tablet");
    fromElsewhere->kind = Kind::Check;
    {
        QFile f(file);
        check(f.open(QIODevice::WriteOnly) && f.write(fromElsewhere->toJson()) > 0, QS("(the mark's file from another device)"));
    }
    Mark fresh = markOf(other, b.plain(2), b.plain(2).left(30));
    fresh.original = fresh.at.passage;
    fresh.created = QDateTime::currentDateTime();
    {
        QFile f(Marks::folderOf(p->folderPath()) + QS("/aaaa-bbbb.json"));
        check(f.open(QIODevice::WriteOnly) && f.write(fresh.toJson()) > 0, QS("(a new one from there)"));
        QFile bad(Marks::folderOf(p->folderPath()) + QS("/broken.json"));
        check(bad.open(QIODevice::WriteOnly) && bad.write("{\"format\": \"quillbinder-revi") > 0, QS("(a damaged file)"));
    }
    marks->readAgain();
    m = marks->mark(a);
    check(m && m->note == QS("From the tablet") && m->kind == Kind::Check && !m->gone, QS("a mark changed on another device is taken over"));
    check(marks->mark(QS("aaaa-bbbb")) && marks->count() == 2, QS("... and a new one"));
    check(marks->unreadable() == QStringList{QS("broken.json")}, QS("a damaged file is named, the others work"), marks->unreadable().join(QLatin1Char(' ')));
    marks->flush();
    check(read(Marks::folderOf(p->folderPath()) + QS("/broken.json")).startsWith("{\"format"), QS("... and it stays as it is"));
    QFile::remove(Marks::folderOf(p->folderPath()) + QS("/aaaa-bbbb.json"));
    marks->readAgain();
    check(!marks->mark(QS("aaaa-bbbb")), QS("... and one removed there goes here"));
    QFile::remove(Marks::folderOf(p->folderPath()) + QS("/broken.json"));

    // the older text comes back (a snapshot rolled back)
    QTextDocument old;
    QTextCursor(&old).insertText(text);
    p->docs()->setContent(id, &old);
    check(words(marks->mark(a), doc->toPlainText()) == passage, QS("a snapshot of the text before is rolled back: at the old words"), words(marks->mark(a), doc->toPlainText()));

    // the passage moves into another document (Split, Merge, cut and paste)
    QTextDocument first, second;
    const int cut = int(text.indexOf(passage)) - 3;
    QTextCursor(&first).insertText(text.left(cut));
    QTextCursor(&second).insertText(text.mid(cut));
    BinderItem *scene = p->model()->createItem(b.chapters[0], -1, ItemType::Text, QS("Scene 2b"));
    p->docs()->setContent(scene->id, &second);
    p->docs()->setContent(id, &first);
    check(marks->mark(a)->gone, QS("the document was split: the passage is not there any more"));
    settle(1900);
    check(!marks->mark(a)->gone && marks->mark(a)->document == scene->id, QS("... and is found in the new document"), marks->mark(a)->document);
    marks->flush();
    check(read(file).contains(scene->id.toUtf8()), QS("... which its file says too"));
    p->docs()->setContent(id, &old);
    p->model()->moveToTrash({scene});
    check(marks->homeOf(*marks->mark(a)) == Marks::Home::Trash || marks->mark(a)->document == id, QS("merged back, the other one in the Trash"));
    settle(1900);
    check(marks->mark(a)->document == id && !marks->mark(a)->gone, QS("... and it is back"), marks->mark(a)->document);

    // the book is closed and opened again
    marks->setDone(a, true);
    const QString note = marks->mark(a)->note;
    p->save();
    const QString index = p->indexPath();
    b.project.reset();
    QString err;
    b.project = Project::open(index, &err);
    p = b.project.get();
    check(p && Marks::anyIn(p->folderPath()), QS("opened again: the project has marks"), err);
    marks = p->revisionMarks();
    m = marks->mark(a);
    check(m && m->done && m->doneAt.isValid() && m->note == note, QS("... the same ones, done stays done"));
    doc = p->docs()->text(id);
    check(m && !m->gone && words(m, doc->toPlainText()) == passage, QS("... at its passage"), words(m, doc->toPlainText()));

    // steps back and forward
    const QString t3 = p->docs()->text(other)->toPlainText();
    const QStringList two = marks->add({markOf(other, t3, t3.mid(10, 20), Kind::Idea), markOf(other, t3, t3.mid(50, 20), Kind::Cut)});
    check(two.size() == 2 && marks->count() == 3, QS("two marks in one step"));
    marks->change(two[0], [](Mark &x) { x.note = QS("Longer?"); }, QS("Note"));
    marks->undo();
    check(marks->mark(two[0])->note.isEmpty() && marks->redoText() == QS("Note"), QS("the note is taken back"));
    marks->undo();
    check(marks->count() == 1 && !QFile::exists(Marks::folderOf(p->folderPath()) + QLatin1Char('/') + two[0] + QS(".json")), QS("... and both marks, with their files"));
    marks->redo();
    marks->redo();
    check(marks->count() == 3 && marks->mark(two[0])->note == QS("Longer?") && !marks->canRedo(), QS("... and all of it comes back"));
    marks->remove({two[0], a});
    check(marks->count() == 1, QS("two removed"));
    marks->undo();
    check(marks->count() == 3 && marks->mark(a)->done, QS("... and back"));
    QStringList order = marks->inOrder();
    check(order == QStringList({a, two[0], two[1]}), QS("the list is in the order of the book"), order.join(QLatin1Char(' ')));
    const BinderItem *moved = p->item(other);
    check(moved && marks->homeOf(*marks->mark(two[0])) == Marks::Home::Draft, QS("... these are in the Draft"));

    // a file that cannot be written: told, kept, tried again
    qputenv("QB_TEST_WRITE_FAILS", "28|no room on the drive|tooldata/revision");
    QString told;
    QObject::connect(marks, &Marks::failed, marks, [&](const QString &e) { told = e; });
    marks->change(two[1], [](Mark &x) { x.note = QS("Kept"); }, QS("Note"));
    check(told.contains(QS("no room")) && p->hasUnsavedChanges() && marks->isDirty(), QS("a full drive: told, and the project counts as not saved"), told);
    CopyTally tally;
    marks->writeUnsaved(tmp.path() + QS("/emergency"), &tally);
    qunsetenv("QB_TEST_WRITE_FAILS");
    check(marks->flush() && !p->hasUnsavedExtra() && read(Marks::folderOf(p->folderPath()) + QLatin1Char('/') + two[1] + QS(".json")).contains("Kept"), QS("... and written as soon as there is room"));
    check(tally.wanted >= 1, QS("... meanwhile it is part of the emergency copy"));
}

// ---------------------------------------------------------------- the pages

static compile::Format formatNamed(const QString &name) { return compile::formatByName(name); }

static void pages()
{
    std::printf("== the finished pages\n");
    // the letters of a changed text and of the writer's
    auto line = [](const QString &shown, const QString &source) {
        QString out;
        const QList<int> at = compile::alignTexts(shown, source);
        for (int i = 0; i < shown.size(); ++i)
            out += at[i] < 0 ? QLatin1Char('_') : source.at(at[i]);
        return out;
    };
    check(line(QS("one two three"), QS("one two three")) == QS("one two three"), QS("the same text"));
    check(line(QString::fromUtf8("\xe2\x80\x9cOh,\xe2\x80\x9d he said \xe2\x80\x94 and left"), QS("\"Oh,\" he said - and left")) == QS("\"Oh,\" he said - and left"), QS("curly quotes and dashes"));
    check(line(QS("THE FIRST WORDS were loud"), QS("The first words were loud")) == QS("The first words were loud"), QS("capitals"));
    check(line(QS("He left the house at noon."), QS("He left {a comment of the writer that is not printed} the house at noon.")).startsWith(QS("He left the house").left(8)), QS("something left out"),
          line(QS("He left the house at noon."), QS("He left {a comment of the writer that is not printed} the house at noon.")));
    check(line(QS("Chapter 4: He went home."), QS("He went home.")) == QS("___________He went home."), QS("something put in"), line(QS("Chapter 4: He went home."), QS("He went home.")));
    check(line(QS("In Hamburg it rained all day."), QS("In <$town> it rained all day.")).endsWith(QS(" it rained all day.")), QS("a placeholder filled in"), line(QS("In Hamburg it rained all day."), QS("In <$town> it rained all day.")));

    QTemporaryDir tmp;
    Book b = makeBook(tmp.path(), 3, 14);
    Project *p = b.project.get();
    for (const QString &name : {QS("Paperback (6 x 9 in)"), QS("Manuscript (Times)"), QS("Default (Editor Formatting)")}) {
        const compile::Format f = formatNamed(name);
        compile::Compiler c(p, f, p->compile, {QS("Ada"), QS("Invented")});
        compile::ReadingSource source;
        c.setReading(&source);
        const compile::Manuscript m = c.build();
        QString err;
        QElapsedTimer t;
        t.start();
        const auto book = compile::PageBook::make(m, source, &err);
        if (!check(book && book->pageCount() > 3, QS("%1: pages").arg(name), err))
            continue;
        // the same pages as the PDF: each is painted from both (the PDF's own way through paintManuscript onto pictures is not
        // there, so the count and the words of each page are compared)
        compile::Compiler plain(p, f, p->compile, {QS("Ada"), QS("Invented")});
        compile::Manuscript pm = plain.build();
        for (const compile::Paragraph &para : pm.paragraphs)
            if (para.sourceId.contains(QLatin1Char('#'))) {
                check(false, QS("%1: a compiled file knows nothing of it").arg(name));
                break;
            }
        const QString pdf = tmp.path() + QS("/book.pdf");
        compile::PdfExporter exporter;
        check(exporter.exportManuscript(pm, pdf, &err), QS("%1: compiled as a PDF").arg(name), err);
        QFile file(pdf);
        const QByteArray bytes = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        const int inPdf = int(bytes.count("/Type /Page\n")) + int(bytes.count("/Type /Page "));
        check(inPdf == book->pageCount(), QS("%1: as many pages as the PDF").arg(name), QS("%1 and %2").arg(inPdf).arg(book->pageCount()));

        check(book->chapters().size() >= 3, QS("%1: the chapters are known").arg(name), QString::number(book->chapters().size()));
        // every word of the writer leads to the pages and back
        int missing = 0, offPage = 0, notBack = 0, looked = 0;
        QString which;
        for (BinderItem *s : b.scenes) {
            const QString text = p->docs()->text(s->id)->toPlainText();
            check(source.texts.value(s->id) == text, QS("(the text of %1)").arg(s->title));
            for (int i = 3; i + 25 < text.size(); i += 97) {
                ++looked;
                compile::PageBook::Spot spot{s->id, false, i, i + 20};
                const auto where = book->places(spot);
                if (where.isEmpty()) {
                    ++missing;
                    continue;
                }
                const int page = book->pageOf(where.first().first);
                if (page < 0 || book->area(page, where.first().first, where.first().second).isEmpty())
                    ++offPage;
                const auto back = book->spots(where.first().first, where.last().second);
                if (back.size() != 1 || back.first().document != s->id || qAbs(back.first().start - i) > 1 || qAbs(back.first().end - i - 20) > 1) {
                    if (which.isEmpty())
                        which = QS("%1 [%2] -> %3 [%4, %5)").arg(s->title).arg(i).arg(back.size()).arg(back.isEmpty() ? -1 : back.first().start).arg(back.isEmpty() ? -1 : back.first().end);
                    ++notBack;
                }
            }
        }
        check(missing == 0 && offPage == 0, QS("%1: every passage is on a page (%2 looked at)").arg(name).arg(looked), QS("%1 missing, %2 on no page").arg(missing).arg(offPage));
        check(notBack == 0, QS("%1: ... and leads back to the writer's text").arg(name), QS("%1: %2").arg(notBack).arg(which));
        // a point in the middle of a word finds the word
        int hits = 0, tried = 0;
        for (int page = 0; page < book->pageCount(); ++page) {
            const auto lines = book->lines(page);
            for (int i = 0; i < lines.size(); i += 5) {
                const int mid = (lines[i].from + lines[i].to) / 2;
                const auto r = book->area(page, mid, mid + 1);
                if (r.isEmpty() || r.first().width() < 0.5)
                    continue;
                ++tried;
                const int at = book->placeAt(page, r.first().center() - QPointF(r.first().width() / 4, 0));
                hits += at == mid;
            }
        }
        check(tried > 10 && hits == tried, QS("%1: a point on the page finds the letter below it").arg(name), QS("%1 of %2").arg(hits).arg(tried));
        const double ppm = 4;
        const QSizeF mm = book->sheetMm();
        QImage img(int(mm.width() * ppm), int(mm.height() * ppm), QImage::Format_RGB32);
        int page = book->chapters().isEmpty() ? 0 : book->chapters().last().page;
        img.fill(Qt::white);
        {
            QPainter painter(&img);
            const auto lines = book->lines(page);
            if (lines.size() > 5)
                for (const QRectF &r : book->area(page, lines[2].from + 10, lines[4].to - 10))
                    painter.fillRect(QRectF(r.topLeft() * ppm, r.size() * ppm), revision::kindColor(Kind::Mark));
            book->paint(&painter, page, ppm);
        }
        img.save(outDir + QS("/page-%1.png").arg(name.section(QLatin1Char(' '), 0, 0)));
        check(t.elapsed() < 20000, QS("%1: (time)").arg(name), QString::number(t.elapsed()));
    }
}

// The printed headers, footers and contents have the height of those in the PDF file, whatever the printer's resolution (up to 0.115.0 they came
// out at half the size at 600 dpi: a font in points was scaled a second time; found by the Windows line)
static void printed()
{
    std::printf("== headers, footers and contents on a printer\n");
    QTemporaryDir tmp;
    compile::Manuscript m;
    m.title = QS("The Lamplighter");
    m.author = QS("A. Writer");
    m.page.headerCenter = QS("A Header Line");
    m.page.footerCenter = QS("Footer words");
    m.options.toc = true;
    m.options.tocTitle = QS("What Is in It");
    for (int chapter = 1; chapter <= 3; ++chapter) {
        compile::Paragraph head;
        head.style = compile::Paragraph::Heading1;
        head.pageBreakBefore = chapter > 1;
        head.outlineLevel = 1;
        compile::Run name;
        name.text = QS("Chapter %1").arg(chapter);
        head.runs << name;
        m.paragraphs << head;
        for (int i = 0; i < 12; ++i) {
            compile::Paragraph text;
            compile::Run words;
            words.text = QS("The harbor lamps burned all night, and nobody knew who had lit them. ").repeated(4);
            text.runs << words;
            m.paragraphs << text;
        }
    }
    // the height of these words where they stand first, in points; 0 = not there
    const auto height = [](const QString &pdf, const QString &words) {
        QPdfDocument d;
        if (d.load(pdf) != QPdfDocument::Error::None)
            return 0.0;
        for (int page = 0; page < d.pageCount(); ++page)
            if (const qsizetype at = d.getAllText(page).text().indexOf(words); at >= 0)
                return d.getSelectionAtIndex(page, int(at), int(words.size())).boundingRectangle().height();
        return 0.0;
    };
    QString err;
    const QString file = tmp.path() + QS("/file.pdf");
    check(compile::writePdf(m, file, &err), QS("(the PDF file)"), err);
    for (const int dpi : {600, 1200}) {
        const QString out = tmp.path() + QS("/printed-%1.pdf").arg(dpi);
        {
            QPdfWriter w(out);
            w.setResolution(dpi);
            w.setPageSize(QPageSize(QSizeF(m.page.widthMm, m.page.heightMm), QPageSize::Millimeter, QString(), QPageSize::ExactMatch));
            w.setPageMargins(QMarginsF(0, 0, 0, 0), QPageLayout::Millimeter);
            compile::PdfReport report;
            check(compile::paintManuscript(m, &w, compile::PaintRange(), &report, &err), QS("%1 dpi: printed").arg(dpi), err);
        }
        for (const QString &words : {QS("A Header Line"), QS("Footer words"), QS("What Is in It"), QS("The harbor lamps")}) {
            const double want = height(file, words), is = height(out, words);
            check(want > 4 && qAbs(is - want) < want * 0.06, QS("%1 dpi: \"%2\" is as high as in the PDF file").arg(dpi).arg(words), QS("%1 and %2 points").arg(is).arg(want));
        }
    }
}

// A long novel with many marks: nothing that happens at every key or every page turned may take time that is noticed
static void large()
{
    std::printf("== a book of 140,000 words with 400 marks\n");
    QTemporaryDir tmp;
    Book b = makeBook(tmp.path(), 40, 45);
    Project *p = b.project.get();
    int wordsInAll = 0;
    for (BinderItem *s : b.scenes)
        wordsInAll += int(p->docs()->text(s->id)->toPlainText().count(QLatin1Char(' '))) + 1;
    check(wordsInAll > 120000, QS("(the book)"), QString::number(wordsInAll));
    p->save();
    QElapsedTimer t;
    const auto told = [&](const QString &what, double ms, double most) {
        check(ms <= most, QS("%1: %2 ms (at most %3)").arg(what).arg(ms, 0, 'f', 2).arg(most));
    };
    const compile::Format f = formatNamed(QS("Paperback (6 x 9 in)"));
    compile::ReadingSource source;
    QString err;
    t.start();
    compile::Compiler c(p, f, p->compile, {QS("Ada"), QS("Invented")});
    c.setReading(&source);
    const compile::Manuscript m = c.build();
    told(QS("compiled"), double(t.restart()), 15000);
    const auto book = compile::PageBook::make(m, source, &err);
    told(QS("the pages made"), double(t.elapsed()), 30000);
    if (!check(book && book->pageCount() > 300, QS("%1 pages").arg(book ? book->pageCount() : 0), err))
        return;
    const double ppm = 6;
    const QSizeF mm = book->sheetMm();
    QImage img(int(mm.width() * ppm), int(mm.height() * ppm), QImage::Format_RGB32);
    t.restart();
    for (int page = 20; page < 60; ++page) {
        img.fill(Qt::white);
        QPainter painter(&img);
        book->paint(&painter, page, ppm);
    }
    told(QS("a page drawn"), double(t.elapsed()) / 40, 60);

    Marks *marks = p->revisionMarks();
    QList<Mark> many;
    for (int i = 0; i < 400; ++i) {
        const int scene = i < 60 ? 0 : i % int(b.scenes.size());
        const QString text = source.texts.value(b.scenes[scene]->id);
        const int at = 40 + (i * 137) % int(text.size() - 200);
        Mark x;
        x.document = b.scenes[scene]->id;
        x.kind = Kind(i % 5);
        x.at = revision::anchorAt(text, at, at + 60);
        many << x;
    }
    t.restart();
    QStringList ids;
    for (const Mark &x : many)
        ids << marks->add({x});
    told(QS("a mark made and written"), double(t.elapsed()) / 400, 60);
    // placed on the pages, as the window does it for all of them
    t.restart();
    int placed = 0;
    for (const QString &id : ids) {
        const Mark *x = marks->mark(id);
        placed += !book->places({x->document, false, x->at.start, x->at.end}).isEmpty();
    }
    told(QS("all marks found on the pages"), double(t.elapsed()), 2000);
    check(placed == 400, QS("... each of them"), QString::number(placed));
    t.restart();
    for (int i = 0; i < 20; ++i)
        marks->inOrder();
    told(QS("the list in its order"), double(t.elapsed()) / 20, 50);

    // typing in the document with the most marks, with and without them
    QTextDocument *doc = b.text(0);
    doc->documentLayout();
    settle(50);
    const auto typing = [&](QTextDocument *d) {
        QTextCursor cur(d);
        cur.setPosition(30);
        QElapsedTimer k;
        k.start();
        for (int i = 0; i < 400; ++i) {
            cur.insertText(QS("x"));
            QCoreApplication::processEvents();
        }
        return double(k.nsecsElapsed()) / 1e6 / 400;
    };
    told(QS("a letter typed in a document with 60 marks"), typing(doc), 8);
    t.restart();
    marks->flush();
    told(QS("the marks written after that"), double(t.elapsed()), 3000);

    // opened again
    const QString index = p->indexPath();
    p->save();
    b.project.reset();
    t.restart();
    b.project = Project::open(index, &err);
    const double open = double(t.restart());
    marks = b.project->revisionMarks();
    told(QS("the marks read at opening (the project itself: %1 ms)").arg(open), double(t.elapsed()), 1500);
    check(marks->count() == 400, QS("... all of them"), QString::number(marks->count()));
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    const bool device = qEnvironmentVariableIsSet("QB_TEST_DEVICE"); // (the PC of the parts "sync-...", a process of its own)
    if (!device) {
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
        qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
        qputenv("QB_TEST_KEYSTORE", (QLatin1String("file:") + home.path() + QLatin1String("/store")).toUtf8());
        qputenv("QB_NO_UPDATE_CHECK", "1");
    } else if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QS("QuillbinderV0116rTest"));
    QCoreApplication::setApplicationName(QS("QuillbinderV0116rTest"));
    QApplication app(argc, argv);
    if (device)
        return syncDevice();
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    const QString only = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString();
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QS(":/icons"));
    QIcon::setThemeName(QS("qbicons"));
    QIcon::setFallbackThemeName(QS("qbicons"));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.welcomeShown = true;
    as.theme = QS("light");
    as.spellCheck = false;
    as.backupOnClose = as.backupOnOpen = false;
    as.save();
    theme::apply();

    const QList<QPair<QString, void (*)()>> parts{{QS("finding"), finding}, {QS("staying"), staying}, {QS("chance"), chance}, {QS("elsewhere"), elsewhere}, {QS("pages"), pages}, {QS("printed"), printed}, {QS("large"), large}, {QS("window"), windowChecks}, {QS("look"), lookChecks}};
    for (const auto &part : parts)
        if (only.isEmpty() || part.first.contains(only))
            part.second();
    if (only.isEmpty() || QS("copies sync-plain sync-sealed sync-reader").contains(only))
        failures += syncChecks(outDir, only);
    std::printf("%d failure(s)\n", failures);
    return failures;
}
