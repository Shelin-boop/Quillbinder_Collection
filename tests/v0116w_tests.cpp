// 0.116.0: who appears where. The names of the characters and places are found in the texts (English and German), the table of the scenes, what the
// writer corrects, and that no text changes.
//
//   xvfb-run -a ./qb_v0116w_tests /tmp/shots       (QB_STORY_PART=names|table|...: one part)
// Exit code = number of failed checks.
static const char *kSuite = "v0116w";
#include <QProcess>
#include <QSignalSpy>
#include "v0116_two.h"
#include "core/Zip.h"
#include "core/collab/PathClass.h"
#include "core/collab/Questions.h"
#include "core/collab/Reconcile.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Vault.h"
#include "import/ScrivenerFormat.h"
#include <QCryptographicHash>
#include <QFileDialog>
#include <QInputDialog>

// ---------------------------------------------------------------- the names in a text

struct Names {
    std::unique_ptr<Project> p;
    explicit Names(const QString &dir)
    {
        QString err;
        p = Project::create(dir, QS("Names"), &err);
        check(p != nullptr, QS("(a project)"), err);
    }
    QString add(const char *category, const char *name, const QVariantMap &values = {})
    {
        const QString id = p->objects()->create(QLatin1String(category), QString(), QString::fromUtf8(name));
        objects::Object o = *p->objects()->object(id);
        for (auto it = values.begin(); it != values.end(); ++it)
            o.values.insert(it.key(), it.value());
        p->objects()->update(o);
        return id;
    }
    Finder finder() const
    {
        Finder f;
        f.setNames(namesOf(p->objects(), *Board::of(p.get())));
        return f;
    }
    // what is found, as "Mara|Mara's" (the words themselves, in the order of the text)
    QString found(const QString &object, const char *text) const
    {
        const QString t = QString::fromUtf8(text);
        QStringList l;
        for (const Finder::Hit &h : finder().find(t))
            if (h.object == object)
                l << t.mid(h.at, h.length);
        return l.join(QLatin1Char('|'));
    }
};

static void names(const QString &W)
{
    Names n(W);
    const QString mara = n.add("characters", "Mara Holt"), lena = n.add("characters", "Lena Holt", {{QS("aliases"), QS("the sister; Lenchen")}}),
                  edda = n.add("characters", "Edda"), ruiz = n.add("characters", "Captain Ruiz"), rose = n.add("characters", "Rose"),
                  jona = n.add("characters", "Jona"), jonas = n.add("characters", "Jonas"), keeper = n.add("characters", "The Keeper"),
                  turned = n.add("characters", "Winter, Paul"), nick = n.add("characters", "Dr. Weiss (the doctor)"), inn = n.add("locations", "Edda's Inn"),
                  harbor = n.add("locations", "Harbor"), old = n.add("locations", "Alter Hafen"), weg = n.add("locations", "Weg"), rain = n.add("weather", "Rain"),
                  han = n.add("characters", "\u771f\u7406");
    const auto is = [&](const QString &object, const char *text, const char *want, const char *what) {
        const QString got = n.found(object, text);
        check(got == QString::fromUtf8(want), QString::fromUtf8(what), QS("\"%1\" in \"%2\"").arg(got, QString::fromUtf8(text)));
    };
    is(mara, "Mara Holt came. Mara sat down.", "Mara Holt|Mara", "The whole name is one hit, the first name alone is one, too");
    is(mara, "Mara's coat, Mara\u2019s hat, MARA!, Maras Mantel", "Mara|Mara|MARA|Maras", "With the endings of English and German, and in capitals");
    is(mara, "Maraschino and Tamara, mara", "", "Not inside another word, and not in small letters");
    is(mara, "Miss Holt left.", "", "The family name that two of them have does not count at first");
    is(lena, "Miss Holt left.", "", "... for none of them");
    is(lena, "Anna-Lena laughed. Lena-Marie did not. Lena did.", "Lena", "A double name is somebody else");
    is(lena, "The sister wrote. She missed the sister, and Lenchen.", "The sister|the sister|Lenchen", "The names under \"Also known as\", with and without a capital");
    is(edda, "Edda's Inn was full. Edda's coat hung there.", "Edda", "The inn named after her is not she");
    is(inn, "Edda's Inn was full. Edda's coat hung there.", "Edda's Inn", "... it is the inn");
    is(ruiz, "Captain Ruiz lied. Ruiz smiled. The captain left.", "Captain Ruiz|Ruiz", "A title alone is nobody at first");
    is(rose, "The rose died. Rose wept. They rose.", "Rose", "A name that is a word as well needs its capital");
    is(jonas, "Jonas and Jona", "Jonas", "Jonas is Jonas");
    is(jona, "Jonas and Jona, Jonas's and Jona's", "Jona|Jona", "... and not Jona with an ending");
    is(keeper, "The Keeper waited. \"Keeper,\" she said.", "The Keeper", "\"The Keeper\" is found with his article only");
    is(turned, "Paul Winter came. Paul sat. Winter was near.", "Paul Winter|Paul|Winter", "\"Winter, Paul\" is Paul Winter");
    is(nick, "Dr. Weiss knocked. Weiss waited.", "Dr. Weiss|Weiss", "What stands in brackets is no name");
    is(harbor, "The harbor lay in fog. Harbor lights. Harbors.", "harbor|Harbor|Harbors", "A place is also found in small letters");
    is(rain, "It began to rain. Rain fell.", "rain|Rain", "... and so is the weather");
    is(old, "Wir trafen uns am alten Hafen. Der Alte Hafen war leer. Die Mauer des Alten Hafens brach.", "alten Hafen|Alte Hafen|Alten Hafens", "German: the name in every case");
    is(weg, "Er ging weg, und der Weg war weit. Sie lief auf dem Weg zu ihm.", "Weg|Weg", "German: \"weg\" is no \"Weg\"");
    is(han, "\u6668\u3001\u771f\u7406\u306f\u7b11\u3063\u305f\u3002\u771f\u7406\uff01", "\u771f\u7406|\u771f\u7406", "A script without spaces between the words");
    // what the writer changes
    Board *b = Board::of(n.p.get());
    NameRules r;
    r.more << QS("the captain");
    b->setRules(ruiz, r);
    is(ruiz, "The captain lied. Captain Ruiz smiled. Another captain left, the Captain too.", "The captain|Captain Ruiz|the Captain", "A name that the writer adds counts, the longest one first");
    r = NameRules();
    r.more << QS("Holt");
    b->setRules(mara, r);
    is(mara, "Miss Holt left.", "Holt", "The family name counts for the one the writer chooses");
    is(lena, "Miss Holt left.", "", "... and not for the other");
    r = NameRules();
    r.off << QS("Winter");
    b->setRules(turned, r);
    is(turned, "Paul sat. Winter was near.", "Paul", "A name that is switched off does not");
    r = NameRules();
    r.exact = true;
    b->setRules(harbor, r);
    is(harbor, "The harbor lay in fog. Harbor lights.", "Harbor", "A place only with its capital, when the writer wants it so");
    r = NameRules();
    r.hidden = true;
    b->setRules(rose, r);
    is(rose, "Rose wept.", "", "Somebody who is left out is not looked for");
    // speed: a long book, many names
    for (int i = 0; i < 150; ++i)
        n.add(i % 3 ? "characters" : "locations", qPrintable(QS("Person%1 Family%2").arg(QChar(QLatin1Char(char('a' + i % 26)))).arg(i)));
    QString book;
    for (int i = 0; book.size() < 600000; ++i)
        book += QString::fromUtf8(kScenes[i % int(std::size(kScenes))].text) + QLatin1Char(' ');
    const Finder f = n.finder();
    QElapsedTimer t;
    t.start();
    const qsizetype hits = f.find(book).size();
    std::printf("      100,000 words, 166 objects: %lld hits in %lld ms\n", static_cast<long long>(hits), static_cast<long long>(t.elapsed()));
    check(hits > 5000 && t.elapsed() < 1500, QS("A book of 100,000 words is looked through in no time"), QString::number(t.elapsed()));
}

// ---------------------------------------------------------------- the table

// a row of the table in letters: a number = named so often, "+" = by hand or on the sheet, "o" = mentioned, "." = not there
static QString rowText(const AppearsModel *m, const Book &b, const QStringList &columns, int scene)
{
    QString t;
    for (const QString &c : columns) {
        const Cell x = m->cellAt(m->rowOf(b.scenes[scene]), b.object.value(c));
        t += x.presence == Presence::Named ? QString::number(x.count) : x.presence == Presence::None ? QS(".") : x.presence == Presence::Mentioned ? QS("o") : QS("+");
    }
    return t;
}

static QStringList columnNames(const AppearsModel *m)
{
    QStringList l;
    for (int i = 0; i < m->columnCount(); ++i)
        l << m->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString();
    return l;
}

static void table(const QString &W)
{
    const Book b = makeBook(W);
    const QByteArray before = textsOf(b.folder);
    Desk d(b.index);
    StoryWindow *s = d.open(QS("storyAppears"));
    check(s && s->tab() == StoryWindow::AppearsTab && s->isVisible(), QS("Project > Who Appears Where opens the window"));
    if (!s)
        return;
    AppearsPage *a = s->appears();
    AppearsModel *m = a->model();
    const QStringList cols{QS("Mara Holt"), QS("Jonas Beck"), QS("Edda"), QS("Captain Ruiz"), QS("Lena Holt"), QS("Rose"), QS("Harbor"), QS("Lighthouse"), QS("Old Mill"), QS("Edda's Inn")};
    const struct { int scene; const char *want; } rows[] = {{0, "3..1..1..."}, {1, "1.1......1"}, {2, ".1.....1.."}, {3, "11....1..."}, {4, "..11......"}, {5, "11..1..1.."}, {7, "11........"}, {10, "1...1..1.."}, {11, "11........"}, {13, "1.......1."}, {17, "11.11..1.."}};
    for (const auto &r : rows)
        check(rowText(m, b, cols, r.scene) == QLatin1String(r.want), QS("Scene %1, \"%2\": who is there and how often").arg(r.scene + 1).arg(QString::fromUtf8(kScenes[r.scene].title)), rowText(m, b, cols, r.scene));
    check(m->rows().size() == 24 && m->rows().at(0).number == 0 && m->rows().at(1).number == 1 && m->rows().at(23).number == 18, QS("The chapters are rows of their own, the scenes are counted through"));
    check(columnNames(m).first() == QS("Mara Holt") && columnNames(m).at(1) == QS("Jonas Beck") && columnNames(m).last() == QS("Rose"), QS("Whoever appears most often stands first"), columnNames(m).join(QLatin1Char('|')));
    shot(s, QS("table"));
    // an absence
    const int edda = int(m->columns().indexOf(b.object.value(QS("Edda"))));
    const Course &c = m->course(edda);
    check(c.count == 3 && c.longest == 10 && c.state.value(m->rowOf(b.scenes[9])) == Course::Away && c.label.value(m->rowOf(b.scenes[9])) == 10, QS("Edda is away for ten scenes: marked, with the number in the middle"), QS("%1 %2").arg(c.count).arg(c.longest));
    check(c.state.value(m->rowOf(b.scenes[2])) == Course::Between && c.state.value(m->rowOf(b.scenes[0])) == Course::Nothing && c.state.value(m->rowOf(b.scenes[17])) == Course::Nothing, QS("A short absence is a thin line; before the first and after the last scene there is nothing"));
    auto *gap = a->findChild<QSpinBox *>(QS("appearsGap"));
    gap->setValue(11);
    check(m->course(int(m->columns().indexOf(b.object.value(QS("Edda"))))).state.value(m->rowOf(b.scenes[9])) == Course::Between, QS("\"Mark absences from: 11 scenes\": ten are none any more"));
    gap->setValue(5);
    // a cell
    click(a->table(), m->rowOf(b.scenes[0]), 0);
    auto *here = a->findChild<QRadioButton *>(QS("appearsHere"));
    auto *found = a->findChild<QLabel *>(QS("appearsFound"));
    auto *passages = a->findChild<QLabel *>(QS("appearsPassages"));
    check(a->titleLabel()->text() == QS("The Ferry") && here->isChecked() && found->text().contains(QS("3 times")) && found->text().contains(QS("Mara (2)")) && found->text().contains(QS("Mara Holt (1)")), QS("A click on a cell: the scene, how often, and under which names"), found->text());
    check(passages->text().count(QS("<a ")) == 3 && passages->text().contains(QS("counted the lamps")), QS("... and the passages"), passages->text());
    shot(s, QS("cell"));
    // the keyboard
    a->table()->setFocus();
    QTest::keyClick(a->table(), Qt::Key_Down);
    check(a->scene() == b.scenes[1], QS("The arrow keys go from scene to scene"));
    QTest::keyClick(a->table(), Qt::Key_Down);
    QTest::keyClick(a->table(), Qt::Key_Down);
    check(a->scene() == b.scenes[3], QS("... and past the row of a chapter"), a->titleLabel()->text());
    QTest::keyClick(a->table(), Qt::Key_Right);
    check(a->object() == b.object.value(QS("Jonas Beck")), QS("... and from name to name"));
    // a passage is shown in the editor
    click(a->table(), m->rowOf(b.scenes[0]), 0);
    emit passages->linkActivated(passages->text().section(QS("href=\""), 3, 3).section(QLatin1Char('"'), 0, 0));
    QTest::qWait(50);
    TextEditor *e = editorOf(d.w.get());
    check(e && e->textCursor().selectedText() == QS("Mara") && e->textCursor().selectionStart() == QString::fromUtf8(kScenes[0].text).indexOf(QS("Mara's")), QS("The third passage is selected in the editor of the program"), e ? QS("%1 at %2").arg(e->textCursor().selectedText()).arg(e->textCursor().selectionStart()) : QS("no editor"));
    // a name at the top
    clickTop(a->table(), edda);
    auto *sum = a->findChild<QLabel *>(QS("appearsSummary"));
    check(a->titleLabel()->text() == QS("Edda") && sum->isVisible() && sum->text().contains(QS("In 3 scenes")) && sum->text().contains(QS("First: A Room Above the Inn")) && sum->text().contains(QS("Last: The Second Ledger")) && sum->text().contains(QS("10 scenes")) && sum->text().contains(QS("2 scene")), QS("A click on a name: its scenes, the first, the last, the longest absence"), sum->text());
    shot(s, QS("column"));
    a->findChild<QPushButton *>(QS("appearsSheet"))->click();
    ObjectsWindow *ow = ObjectsWindow::existing(d.p());
    check(ow && ow->panel()->currentObject() == b.object.value(QS("Edda")), QS("\"Open Its Sheet\" shows the object"));
    if (ow)
        ow->close();
    // what is shown
    auto *show = a->findChild<QComboBox *>(QS("appearsShow"));
    const auto choose = [](QComboBox *box, int i) {
        box->setCurrentIndex(i);
        emit box->activated(i);
    };
    choose(show, show->findData(QS("locations")));
    check(columnNames(m).size() == 4 && !columnNames(m).contains(QS("Edda")), QS("Show: only the places"), columnNames(m).join(QLatin1Char('|')));
    choose(show, 0);
    auto *order = a->findChild<QComboBox *>(QS("appearsOrder"));
    choose(order, 1);
    check(columnNames(m).mid(0, 3) == QStringList({QS("Captain Ruiz"), QS("Harbor"), QS("Mara Holt")}) && columnNames(m).last() == QS("Rose"), QS("Order: whoever appears first"), columnNames(m).join(QLatin1Char('|')));
    choose(order, 2);
    check(columnNames(m).mid(0, 4) == QStringList({QS("Captain Ruiz"), QS("Edda"), QS("Edda's Inn"), QS("Harbor")}) && columnNames(m).last() == QS("Rose"), QS("Order: by name"), columnNames(m).join(QLatin1Char('|')));
    choose(order, 0);
    // chapters
    auto *rowsBox = a->findChild<QComboBox *>(QS("appearsRows"));
    click(a->table(), m->rowOf(b.scenes[4]), 0);
    choose(rowsBox, 1);
    check(m->rowCount() == 6 && m->rows().at(1).title == QS("Chapter 2") && m->cellAt(0, b.object.value(QS("Mara Holt"))).count == 4 && m->cellAt(1, b.object.value(QS("Jonas Beck"))).count == 2, QS("Rows: chapters, with the sums of their scenes"));
    check(a->scene() == b.chapters[1] && gap->suffix().contains(QS("chapter")), QS("... and the chosen scene becomes its chapter"));
    shot(s, QS("chapters"));
    choose(rowsBox, 0);
    check(a->scene() == b.scenes[3], QS("... and back"));
    // narrow and upright
    s->resize(qMin(700, QFontMetrics(a->font()).height() * 44), 900); // (narrow is measured in lines of text: a system with smaller letters needs less)
    check(soon(60, [&] { return a->panelArea()->mapTo(a, QPoint(0, 0)).y() > a->table()->mapTo(a, QPoint(0, 0)).y() + 200 && a->panelArea()->width() > a->width() * 8 / 10; }), QS("In a narrow window the panel is below the table"));
    shot(s, QS("upright"));
    s->resize(1100, 720);
    check(soon(60, [&] { return a->panelArea()->mapTo(a, QPoint(0, 0)).x() > a->table()->mapTo(a, QPoint(0, 0)).x() + 400; }), QS("... and beside it again in a wide one"));
    // the window again
    a->table()->setFocus();
    s->close();
    check(soon(30, [&] { return !StoryWindow::existing(d.p()); }), QS("The window closes"));
    s = d.open(QS("storyAppears"));
    check(s && s->appears()->findChild<QComboBox *>(QS("appearsOrder"))->currentIndex() == 0
#ifndef Q_OS_ANDROID // (a window fills the screen there)
          && s->width() == 1100
#endif
          , QS("... and opens as it was"));
    d.p()->save();
    d.w->closeProject();
    check(textsOf(b.folder) == before, QS("No file of a text or an object changed"));
    check(!QFileInfo::exists(b.folder + QS("/tooldata/who-appears")), QS("... and nothing is written while nothing was corrected"));
}

// ---------------------------------------------------------------- what the writer corrects

static QString sceneFile(const Book &b, int scene) { return b.folder + QLatin1Char('/') + Board::filesOf(b.scenes[scene]).first(); }

static void corrected(const QString &W)
{
    const Book b = makeBook(W);
    const QByteArray before = textsOf(b.folder);
    Desk d(b.index);
    StoryWindow *s = d.open(QS("storyAppears"));
    AppearsPage *a = s->appears();
    AppearsModel *m = a->model();
    const auto column = [&](const char *name) { return int(m->columns().indexOf(b.object.value(QLatin1String(name)))); };
    const auto cell = [&](int scene, const char *name) { return m->cellAt(m->rowOf(b.scenes[scene]), b.object.value(QLatin1String(name))).presence; };
    auto *here = a->findChild<QRadioButton *>(QS("appearsHere")), *mentioned = a->findChild<QRadioButton *>(QS("appearsMentioned")), *no = a->findChild<QRadioButton *>(QS("appearsNot"));
    // Lena is only thought of in scene 6
    click(a->table(), m->rowOf(b.scenes[5]), column("Lena Holt"));
    check(here->isChecked(), QS("(Lena is named in \"Salt\")"));
    clickRadio(mentioned);
    check(soon(60, [&] { return cell(5, "Lena Holt") == Presence::Mentioned && mentioned->isChecked(); }), QS("\"Is only mentioned\": a ring in the table"));
    const int lena = column("Lena Holt");
    check(soon(0, [&] { return m->course(lena).first == m->rowOf(b.scenes[10]); }), QS("... and she appears for the first time where she really does"));
    // somebody else is meant
    click(a->table(), m->rowOf(b.scenes[11]), column("Mara Holt"));
    clickRadio(no);
    check(soon(60, [&] { return cell(11, "Mara Holt") == Presence::None && no->isChecked() && a->findChild<QLabel *>(QS("appearsFound"))->text().contains(QS("1")); }), QS("\"Is not in this scene\": gone from the table, the passages stay in view"));
    // not named, but there
    click(a->table(), m->rowOf(b.scenes[6]), column("Edda"));
    check(no->isChecked(), QS("(Edda is not named in \"Letters\")"));
    clickRadio(here);
    check(soon(60, [&] { return cell(6, "Edda") == Presence::Here && m->course(column("Edda")).longest == 8; }), QS("\"Is in this scene\": a check mark, and the long absence is two parts"), QString::number(m->course(column("Edda")).longest));
    check(!filesIn(b.folder + QS("/tooldata/who-appears")).isEmpty() || until([&] { return QFileInfo::exists(sceneFile(b, 6)); }, 3000), QS("It is written down at once"));
    // by the button
    click(a->table(), m->rowOf(b.scenes[6]), column("Mara Holt"));
    auto *also = a->findChild<ChipList *>(QS("appearsAlso"));
    check(also->chips().size() == 1 && also->chips().first().text == QS("Edda"), QS("\"Also in this scene\" names the others"));
    next(QString(), [&](QWidget *w) {
        auto *c = qobject_cast<ObjectChooser *>(w);
        check(c != nullptr, QS("(the window to choose an object)"));
        if (!c)
            return;
        bool eddaThere = false;
        for (int i = 0; i < c->list()->count(); ++i) {
            eddaThere = eddaThere || c->list()->item(i)->text().contains(QS("Edda")) != c->list()->item(i)->text().contains(QS("Inn"));
            if (c->list()->item(i)->text().contains(QS("Lighthouse")))
                c->list()->setCurrentRow(i);
        }
        check(!eddaThere, QS("It offers only those who are not there yet"));
        QTest::keyClick(c->list(), Qt::Key_Return);
        if (c->isVisible())
            c->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    also->addButton()->click();
    check(soon(60, [&] { return cell(6, "Lighthouse") == Presence::Here; }), QS("\"+\" adds a place that the text does not name"));
    // the menu of a cell
    const int row = m->rowOf(b.scenes[12]);
    a->table()->scrollTo(m->index(row, column("Jonas Beck")));
    nextMenu(QS("Is Only Mentioned"));
    emit a->table()->customContextMenuRequested(cellAt(a->table(), row, column("Jonas Beck")));
    check(soon(60, [&] { return cell(12, "Jonas Beck") == Presence::Mentioned; }), QS("The same from the menu of the right mouse button"));
    shot(s, QS("corrected"));
    // back and forth
    s->undoAction()->trigger();
    check(soon(60, [&] { return cell(12, "Jonas Beck") == Presence::Named; }), QS("Undo takes the last one back"));
    for (int i = 0; i < 4; ++i)
        s->undoAction()->trigger();
    check(soon(60, [&] { return !s->undoAction()->isEnabled() && cell(5, "Lena Holt") == Presence::Named && cell(6, "Edda") == Presence::None && cell(11, "Mara Holt") == Presence::Named; }), QS("... and all of them, one by one"));
    check(until([&] { return filesIn(b.folder + QS("/tooldata/who-appears")).isEmpty(); }, 3000), QS("... and no file is left"));
    for (int i = 0; i < 5; ++i)
        s->redoAction()->trigger();
    check(soon(60, [&] { return !s->redoAction()->isEnabled() && cell(12, "Jonas Beck") == Presence::Mentioned && cell(5, "Lena Holt") == Presence::Mentioned; }), QS("Redo brings them back"));
    // back to what the text says: nothing is kept for it
    click(a->table(), m->rowOf(b.scenes[11]), column("Mara Holt"));
    clickRadio(here);
    check(soon(60, [&] { return cell(11, "Mara Holt") == Presence::Named && Board::of(d.p())->mark(b.scenes[11], b.object.value(QS("Mara Holt"))) == Mark::None; }), QS("Set back to what the text says, it is no correction any more"));
    // closed in the same moment, and opened again
    click(a->table(), m->rowOf(b.scenes[14]), column("Jonas Beck"));
    clickRadio(mentioned);
    d.w->closeProject();
    check(QFileInfo::exists(sceneFile(b, 14)), QS("Closed right after a correction: it is written"));
    check(textsOf(b.folder) == before, QS("No file of a text or an object changed"));
    const QJsonObject o = jsonIn(sceneFile(b, 5));
    check(o.value(QS("scene")).toString() == b.scenes[5] && o.value(QS("marks")).toObject().value(b.object.value(QS("Lena Holt"))).toString() == QS("mentioned"), QS("(the file says what it should)"), QString::fromUtf8(QJsonDocument(o).toJson()));
    check(d.w->openProject(b.index), QS("(opened again)"));
    s = d.open(QS("storyAppears"));
    m = s->appears()->model();
    check(cell(5, "Lena Holt") == Presence::Mentioned && cell(6, "Edda") == Presence::Here && cell(14, "Jonas Beck") == Presence::Mentioned, QS("Opened again, the corrections are there"));
}

// ---------------------------------------------------------------- the mouse, the pen, a finger

static void pointers(const QString &W)
{
    const Book b = makeBook(W);
    Desk d(b.index);
    StoryWindow *s = d.open(QS("storyAppears"));
    AppearsPage *a = s->appears();
    StoryTable *t = a->table();
    AppearsModel *m = a->model();
    tap(t->viewport(), cellAt(t, m->rowOf(b.scenes[1]), 0));
    check(a->scene() == b.scenes[1] && a->object() == m->columns().first(), QS("A finger chooses a cell"), a->titleLabel()->text());
    auto *mentioned = a->findChild<QRadioButton *>(QS("appearsMentioned"));
    tap(mentioned, QPoint(30, mentioned->height() / 2));
    check(soon(60, [&] { return m->cellAt(m->rowOf(b.scenes[1]), m->columns().first()).presence == Presence::Mentioned; }), QS("... and corrects it"));
    penTap(t->viewport(), cellAt(t, m->rowOf(b.scenes[2]), 1));
    check(a->scene() == b.scenes[2], QS("The pen chooses a cell"), a->titleLabel()->text());
    auto *no = a->findChild<QRadioButton *>(QS("appearsNot"));
    penTap(no, QPoint(8, no->height() / 2));
    check(soon(60, [&] { return m->cellAt(m->rowOf(b.scenes[2]), a->object()).presence == Presence::None; }), QS("... and corrects it"));
    QHeaderView *top = t->horizontalHeader();
    tap(top->viewport(), QPoint(top->sectionViewportPosition(2) + 10, top->height() / 2));
    check(a->titleLabel()->text() == m->headerData(2, Qt::Horizontal, Qt::DisplayRole).toString(), QS("A finger on a name shows its scenes"), a->titleLabel()->text());
    check(t->horizontalHeader()->sectionSize(0) >= 36 && t->verticalHeader()->sectionSize(1) >= 26, QS("The cells are large enough for a finger"));
    const int row = m->rowOf(b.scenes[3]);
    const QPoint at = cellAt(t, row, 0);
    QTest::mouseClick(t->viewport(), Qt::LeftButton, {}, at);
    QTest::qWait(120);
    QMouseEvent twice(QEvent::MouseButtonDblClick, QPointF(at), t->viewport()->mapToGlobal(QPointF(at)), Qt::LeftButton, Qt::LeftButton, {});
    QApplication::sendEvent(t->viewport(), &twice);
    QTest::qWait(40);
    EditorPane *pane = paneOf(d.w.get());
    check(pane && pane->currentItem() && pane->currentItem()->id == b.scenes[3], QS("A double-click opens the scene in the editor"), pane && pane->currentItem() ? pane->currentItem()->title : QS("nothing"));
}

// ---------------------------------------------------------------- while the writer works on

static void alive(const QString &W)
{
    const Book b = makeBook(W);
    Desk d(b.index);
    Project *p = d.p();
    StoryWindow *s = d.open(QS("storyAppears"));
    AppearsPage *a = s->appears();
    AppearsModel *m = a->model();
    const auto count = [&](int scene, const char *name) { return m->cellAt(m->rowOf(b.scenes[scene]), b.object.value(QLatin1String(name))).count; };
    const int scans = s->who()->scans();
    check(scans == 18, QS("Each text was read once"), QString::number(scans));
    d.w->toolShowDocument(b.scenes[6]);
    TextEditor *e = editorOf(d.w.get());
    e->moveCursor(QTextCursor::End);
    QTest::keyClicks(e, QS(" Then Edda knocked, and Jonas."));
    check(until([&] { return count(6, "Edda") == 1 && count(6, "Jonas Beck") == 1; }, 5000), QS("What is typed in the editor is in the table a moment later"));
    check(s->who()->scans() <= scans + 2, QS("... and only this text was read again"), QString::number(s->who()->scans() - scans));
    // a new character
    const QString toma = p->objects()->create(QS("characters"), QString(), QS("Sunday"));
    check(until([&] { return m->columns().contains(toma) && m->cellAt(m->rowOf(b.scenes[2]), toma).count == 1; }, 5000), QS("A new object gets its column, and is looked for"));
    objects::Object o = *p->objects()->object(toma);
    o.name = QS("Letters");
    p->objects()->update(o);
    check(until([&] { return columnNames(m).contains(QS("Letters")) && m->cellAt(m->rowOf(b.scenes[2]), toma).count == 0; }, 5000), QS("... under its new name as well"));
    p->objects()->remove(toma);
    check(until([&] { return !m->columns().contains(toma); }, 5000), QS("... and goes when it is deleted"));
    // the binder
    a->showScene(b.scenes[4]);
    p->model()->moveItems({p->item(b.scenes[4])}, p->item(b.chapters[0]), 0);
    check(until([&] { return m->rowOf(b.scenes[4]) == 1 && m->rows().at(1).number == 1; }, 5000) && a->scene() == b.scenes[4], QS("A scene that is moved in the binder moves in the table, and stays chosen"));
    p->model()->moveToTrash({p->item(b.scenes[9])});
    check(until([&] { return m->rowOf(b.scenes[9]) < 0; }, 5000), QS("A scene in the Trash leaves the table"));
    // the scenes that were corrected and deleted for good take their files along
    Board *board = d.board();
    board->setMark(b.scenes[9], b.object.value(QS("Edda")), Mark::Here);
    board->setMark(b.scenes[8], b.object.value(QS("Edda")), Mark::Here);
    check(board->flush() && QFileInfo::exists(sceneFile(b, 9)), QS("(a correction of a scene in the Trash)"));
    check(p->model()->emptyTrash() && !QFileInfo::exists(sceneFile(b, 9)) && QFileInfo::exists(sceneFile(b, 8)), QS("Empty Trash removes what was kept for the scene, and nothing of another one"));
    board->setMark(b.scenes[8], b.object.value(QS("Edda")), Mark::None);
    check(board->flush() && !QFileInfo::exists(sceneFile(b, 9)), QS("... and it does not come back"));
    // nothing is done for a window that is not there
    s->hide();
    const int now = s->who()->scans();
    QTest::keyClicks(e, QS(" And Lena."));
    check(soon(2200, [&] { return s->who()->scans() == now; }), QS("A hidden window reads nothing"));
    s->show();
    check(until([&] { return count(6, "Lena Holt") == 1; }, 5000), QS("... and catches up when it is shown"));
}

// ---------------------------------------------------------------- Names to Look For...

static void dialog(const QString &W)
{
    const Book b = makeBook(W);
    Desk d(b.index);
    StoryWindow *s = d.open(QS("storyAppears"));
    AppearsPage *a = s->appears();
    AppearsModel *m = a->model();
    const auto count = [&](int scene, const char *name) { return m->cellAt(m->rowOf(b.scenes[scene]), b.object.value(QLatin1String(name))).count; };
    const auto run = [&](const std::function<void(NamesDialog *)> &f) {
        next(QS("storyNamesDialog"), [&](QWidget *w) { f(qobject_cast<NamesDialog *>(w)); });
        a->findChild<QToolButton *>(QS("appearsNames"))->click();
        QTest::qWait(400); // (the names are read a moment after the change)
        until([&] { return s->who()->pending() == 0; });
        s->reloadNow();
    };
    const auto pick = [](NamesDialog *n, const QString &who) {
        for (int i = 0; i < n->objectList()->count(); ++i)
            if (n->objectList()->item(i)->text() == who)
                n->objectList()->setCurrentRow(i);
    };
    const auto listed = [](NamesDialog *n) {
        QStringList l;
        for (int i = 0; i < n->nameList()->count(); ++i)
            l << (n->nameList()->item(i)->checkState() == Qt::Checked ? QS("+") : QS("-")) + n->nameList()->item(i)->data(Qt::UserRole).toString();
        return l.join(QLatin1Char('|'));
    };
    check(count(4, "Captain Ruiz") == 1, QS("(\"The captain had lied\" does not count at first)"));
    run([&](NamesDialog *n) {
        pick(n, QS("Captain Ruiz"));
        check(listed(n) == QS("+Captain Ruiz|+Ruiz") && !n->smallBox()->isVisible(), QS("The names of Captain Ruiz"), listed(n));
        QTest::keyClicks(n->newName(), QS("the captain"));
        QTest::keyClick(n->newName(), Qt::Key_Return);
        check(n->isVisible() && listed(n) == QS("+Captain Ruiz|+Ruiz|+the captain"), QS("Enter adds the name, and the window stays"), listed(n));
        pick(n, QS("Mara Holt"));
        check(listed(n) == QS("+Mara Holt|+Mara|-Holt") && n->nameList()->item(2)->text().contains(QS("Lena Holt")), QS("The family name is there, switched off, with the other one who has it"), listed(n));
        n->nameList()->item(2)->setCheckState(Qt::Checked);
        pick(n, QS("Harbor"));
        check(n->smallBox()->isVisible() && n->smallBox()->isChecked(), QS("A place: also in small letters"));
        n->smallBox()->setChecked(false);
        pick(n, QS("Rose"));
        n->hideBox()->setChecked(true);
        pick(n, QS("Mara Holt"));
        check(listed(n) == QS("+Mara Holt|+Mara|+Holt"), QS("What was changed is there when one comes back"), listed(n));
        shot(n, QS("names"));
        n->accept();
    });
    check(count(4, "Captain Ruiz") == 2 && count(3, "Mara Holt") == 2 && count(0, "Harbor") == 0 && !columnNames(m).contains(QS("Rose")), QS("All of it counts in the table"), QS("%1 %2 %3").arg(count(4, "Captain Ruiz")).arg(count(3, "Mara Holt")).arg(count(0, "Harbor")));
    run([&](NamesDialog *n) {
        pick(n, QS("Captain Ruiz"));
        check(listed(n) == QS("+Captain Ruiz|+Ruiz|+the captain"), QS("Opened again, the names are there"), listed(n));
        n->nameList()->setCurrentRow(2);
        n->findChild<QPushButton *>(QS("namesRemove"))->click();
        n->nameList()->item(1)->setCheckState(Qt::Unchecked);
        pick(n, QS("Mara Holt"));
        n->nameList()->item(2)->setCheckState(Qt::Unchecked);
        pick(n, QS("Rose"));
        n->hideBox()->setChecked(false);
        n->accept();
    });
    check(count(4, "Captain Ruiz") == 1 && count(9, "Captain Ruiz") == 0 && count(3, "Mara Holt") == 1 && columnNames(m).contains(QS("Rose")), QS("... and can be taken back, one by one"));
    run([&](NamesDialog *n) {
        pick(n, QS("Mara Holt"));
        n->nameList()->item(1)->setCheckState(Qt::Unchecked);
        n->reject();
    });
    check(count(3, "Mara Holt") == 1, QS("Cancel changes nothing"));
}

// ---------------------------------------------------------------- nothing is lost

static void safe(const QString &W)
{
    const Book b = makeBook(W);
    Desk d(b.index);
    Board *board = d.board();
    const QString edda = b.object.value(QS("Edda")), mara = b.object.value(QS("Mara Holt"));
    // a file that cannot be written: it stays, the project counts as not saved, and it is tried again
    QSignalSpy failed(board, &Board::saveFailed);
    QDir().mkpath(sceneFile(b, 2) + QS("/in the way"));
    board->setMark(b.scenes[2], edda, Mark::Here);
    QString err;
    check(!board->flush(&err) && board->isDirty() && !err.isEmpty() && failed.size() == 1, QS("A file that cannot be written: the program says so"), err);
    check(d.p()->hasUnsavedChanges() && board->mark(b.scenes[2], edda) == Mark::Here, QS("... the correction stays, and the project counts as not saved"));
    QTemporaryDir copy;
    check(board->writeUnsaved(copy.path(), nullptr) == 1 && !filesIn(copy.path() + QS("/tooldata/who-appears")).isEmpty(), QS("... and it is in an emergency copy"));
    QDir(sceneFile(b, 2)).removeRecursively();
    check(board->flush() && !board->isDirty() && QFileInfo(sceneFile(b, 2)).isFile(), QS("... and it is written when it can be"));
    // keys of a later version stay
    QJsonObject o = jsonIn(sceneFile(b, 2));
    o.insert(QS("later"), QS("something that this version does not know"));
    {
        QFile f(sceneFile(b, 2));
        check(f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) > 0, QS("(a later version wrote something more)"));
    }
    const auto taken = [&](int scene) { board->readAgain({QS("tooldata/who-appears/") + QFileInfo(sceneFile(b, scene)).fileName()}); };
    taken(2);
    board->setMark(b.scenes[2], mara, Mark::Mentioned);
    check(board->flush() && jsonIn(sceneFile(b, 2)).value(QS("later")).toString().startsWith(QS("something")) && jsonIn(sceneFile(b, 2)).value(QS("marks")).toObject().size() == 2, QS("What a later version wrote into the file stays"));
    // another device changed it
    StoryWindow *s = d.open(QS("storyAppears"));
    AppearsModel *m = s->appears()->model();
    o = jsonIn(sceneFile(b, 2));
    o.insert(QS("marks"), QJsonObject{{edda, QS("mentioned")}});
    {
        QFile f(sceneFile(b, 2));
        check(f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) > 0, QS("(another device changed the scene)"));
    }
    board->setMark(b.scenes[3], edda, Mark::Here); // (not written yet)
    taken(2);
    check(soon(80, [&] { return m->cellAt(m->rowOf(b.scenes[2]), edda).presence == Presence::Mentioned && board->mark(b.scenes[2], mara) == Mark::None; }), QS("A change of another device is in the table"));
    check(board->mark(b.scenes[3], edda) == Mark::Here && board->flush() && QFileInfo::exists(sceneFile(b, 3)), QS("... and what was not written yet here is not lost by it"));
    // a damaged file is nobody's end
    {
        QFile f(sceneFile(b, 3));
        check(f.open(QIODevice::WriteOnly) && f.write("{ not json") > 0, QS("(a damaged file)"));
    }
    taken(3);
    check(board->mark(b.scenes[2], edda) == Mark::Mentioned && board->mark(b.scenes[3], edda) == Mark::Here, QS("A damaged file changes nothing that is here"));
    // both changed one scene since they had the same: both changes stay, a place that both changed is the other device's
    const QString lena = b.object.value(QS("Lena Holt")), jonas = b.object.value(QS("Jonas Beck"));
    const auto there = [&](const QJsonObject &marks) {
        QJsonObject x = jsonIn(sceneFile(b, 2));
        x.insert(QS("marks"), marks);
        QFile f(sceneFile(b, 2));
        return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(x).toJson()) > 0;
    };
    board->setMark(b.scenes[2], lena, Mark::Here); // (not written yet)
    check(there({{edda, QS("mentioned")}, {mara, QS("not")}}), QS("(another device changed another name in the same scene)"));
    taken(2);
    check(board->mark(b.scenes[2], lena) == Mark::Here && board->mark(b.scenes[2], mara) == Mark::Not && board->mark(b.scenes[2], edda) == Mark::Mentioned && board->isDirty(), QS("Two changes in one scene are joined"));
    check(board->flush() && jsonIn(sceneFile(b, 2)).value(QS("marks")).toObject().size() == 3, QS("... and written together"));
    board->setMark(b.scenes[2], lena, Mark::None);
    check(there({{edda, QS("here")}, {mara, QS("not")}, {lena, QS("here")}}), QS("(another device changed one more)"));
    taken(2);
    check(board->mark(b.scenes[2], lena) == Mark::None && board->mark(b.scenes[2], edda) == Mark::Here && board->flush() && jsonIn(sceneFile(b, 2)).value(QS("marks")).toObject().size() == 2, QS("... also when something was taken back here"));
    // what was written is not read back as another device's
    board->setMark(b.scenes[2], jonas, Mark::Here);
    board->readAgain({QS("tooldata/who-appears/") + QFileInfo(sceneFile(b, 2)).fileName()}, true);
    check(board->mark(b.scenes[2], jonas) == Mark::Here && board->isDirty() && board->flush(), QS("A change of this window that arrives in the folder takes nothing back that came after it"));
    d.w->closeProject();
}

// ---------------------------------------------------------------- two devices, an encrypted project, the Scrivener format

static void two(const QString &W)
{
    const Book b = makeBook(W);
    const QString edda = b.object.value(QS("Edda")), mara = b.object.value(QS("Mara Holt")), lena = b.object.value(QS("Lena Holt"));
    Two t(W, b);
    if (!t.ok)
        return;
    StoryWindow *sa = t.open(t.a, QS("storyAppears")), *sb = t.open(t.b, QS("storyAppears"));
    const auto cell = [&](StoryWindow *s, int scene, const QString &object) { AppearsModel *m = s->appears()->model(); return m->cellAt(m->rowOf(b.scenes[scene]), object).presence; };
    t.a.board()->setMark(b.scenes[5], lena, Mark::Mentioned);
    check(until([&] { return cell(sb, 5, lena) == Presence::Mentioned; }, 15000), QS("A correction on one device is in the open window of the other"));
    t.b.board()->setMark(b.scenes[6], edda, Mark::Here);
    check(until([&] { return cell(sa, 6, edda) == Presence::Here; }, 15000), QS("... and the other way round"));
    // both at the same moment, in different scenes
    t.a.board()->setMark(b.scenes[7], edda, Mark::Here);
    t.b.board()->setMark(b.scenes[8], edda, Mark::Here);
    QElapsedTimer el;
    el.start();
    const bool both = until([&] { return cell(sb, 7, edda) == Presence::Here && cell(sa, 8, edda) == Presence::Here && cell(sa, 7, edda) == Presence::Here && cell(sb, 8, edda) == Presence::Here; }, 15000);
    const QString state = QS("desk %1 %2, tablet %3 %4; files %5 / %6; not written %7 %8; after %9 ms; marks of the tablet %10 %11")
                              .arg(int(cell(sa, 7, edda))).arg(int(cell(sa, 8, edda))).arg(int(cell(sb, 7, edda))).arg(int(cell(sb, 8, edda)))
                              .arg(filesIn(t.a.folder + QS("/tooldata/who-appears")).size()).arg(filesIn(t.b.folder + QS("/tooldata/who-appears")).size())
                              .arg(t.a.board()->isDirty()).arg(t.b.board()->isDirty()).arg(el.elapsed())
                              .arg(int(t.b.board()->mark(b.scenes[7], edda))).arg(int(t.b.board()->mark(b.scenes[8], edda)));
    check(both, QS("Both at the same time in two scenes: each has both"), state);
    // one after the other in the same scene
    t.a.board()->setMark(b.scenes[9], edda, Mark::Here);
    check(until([&] { return cell(sb, 9, edda) == Presence::Here; }, 15000), QS("(a scene that both correct)"));
    QTest::qWait(300);
    t.b.board()->setMark(b.scenes[9], mara, Mark::Mentioned);
    check(until([&] { return cell(sa, 9, mara) == Presence::Mentioned && cell(sa, 9, edda) == Presence::Here; }, 15000), QS("One after the other in the same scene: both corrections are there"));
    // at the same moment in the same scene: the host refuses the one that comes second, and its window puts both together
    t.a.board()->setMark(b.scenes[10], edda, Mark::Here);
    t.b.board()->setMark(b.scenes[10], lena, Mark::Here);
    const auto four = [&] {
        QString out;
        for (auto *d : {&t.a, &t.b})
            for (const QString &who : {edda, lena})
                out += d->board()->mark(b.scenes[10], who) == Mark::Here ? QLatin1Char('x') : QLatin1Char('-');
        return out;
    };
    const bool joined = until([&] { return four() == QS("xxxx"); }, 15000);
    check(joined, QS("At the same moment in the same scene: both corrections are there on both"), four());
    // taken back there
    t.b.board()->setMark(b.scenes[5], lena, Mark::None);
    check(until([&] { return cell(sa, 5, lena) == Presence::Named; }, 15000), QS("A correction that is taken back on one device is gone on the other"));
    check(until([&] { return !t.a.board()->isDirty() && !t.b.board()->isDirty(); }, 15000) && until([&] { return filesIn(t.a.folder + QS("/tooldata/who-appears")) == filesIn(t.b.folder + QS("/tooldata/who-appears")) && filesIn(t.a.folder + QS("/tooldata/who-appears")).size() == 5; }, 15000),
          QS("Both have the same files"), filesIn(t.a.folder + QS("/tooldata/who-appears")).join(QLatin1Char('|')) + QS(" / ") + filesIn(t.b.folder + QS("/tooldata/who-appears")).join(QLatin1Char('|')));
}

// An encrypted project, the other file format, Save As, the copies and the backup: what was noted goes with the book
static void kept(const QString &W)
{
    const auto saveAs = [](const QString &path) {
        const auto name = [path](QWidget *w) {
            auto *d = qobject_cast<QFileDialog *>(w);
            check(d != nullptr, QS("(the window for the name)"), w->objectName());
            if (!d)
                return;
            d->setDirectory(QFileInfo(path).absolutePath());
            if (auto *name = d->findChild<QLineEdit *>(QS("fileNameEdit")))
                name->setText(QFileInfo(path).fileName());
            QMetaObject::invokeMethod(d, "accept", Qt::DirectConnection);
        };
#ifdef Q_OS_ANDROID // (the format is asked for first)
        next(QString(), [name, path](QWidget *w) {
            auto *q = qobject_cast<QInputDialog *>(w);
            check(q != nullptr, QS("(the window for the format)"), w->objectName());
            if (!q)
                return w->close(), void();
            for (const QString &item : q->comboBoxItems())
                if (item.contains(path.endsWith(QS(".scriv")) ? QS("*.scriv") : QS("*.qbx")))
                    q->setTextValue(item);
            q->accept();
            QTimer::singleShot(0, qApp, [name] { next(QString(), name); });
        });
#else
        next(QString(), name);
#endif
    };
    const QString notes = QS("/tooldata/who-appears");
    {
        QDir().mkpath(W + QS("/plain"));
        const Book b = makeBook(W + QS("/plain"));
        const QString edda = b.object.value(QS("Edda")), mara = b.object.value(QS("Mara Holt"));
        Desk d(b.index);
        d.board()->setMark(b.scenes[2], edda, Mark::Here);
        d.board()->flush();
        QPointer<StoryWindow> s = d.open(QS("storyAppears"));
        check(s != nullptr, QS("(the window is open)"));
        // a backup made right after a correction has it
        d.board()->setMark(b.scenes[4], mara, Mark::Mentioned);
        QString out, err;
        QDir().mkpath(W + QS("/backups"));
        check(backup::backupProject(d.p(), W + QS("/backups"), 5, &out, &err), QS("(a backup)"), err);
        const ZipReader zip(out);
        check(zip.fileNames().filter(QS("tooldata/who-appears/s-")).size() == 2, QS("A backup has the corrections, also the one of a moment ago"), zip.fileNames().filter(QS("tooldata")).join(QLatin1Char(' ')));
        // Save As, in Scrivener's format: what is not written yet goes into the new project, the original stays
        const QStringList before = filesIn(b.folder + notes);
        QDir().mkpath(W + QS("/new"));
        saveAs(W + QS("/new/Other Road.scriv"));
        d.board()->setMark(b.scenes[6], edda, Mark::Here);
        d.press(QS("saveAs"));
        check(until([&] { return d.p() && d.p()->title() == QS("Other Road"); }), QS("(the book is saved in Scrivener's format)"), d.p() ? d.p()->title() : QString());
        check(s.isNull() || !s->isVisible(), QS("The window of the other project is closed"));
        check(filesIn(b.folder + notes) == before, QS("The original stays as it was"), filesIn(b.folder + notes).join(QLatin1Char(' ')));
        check(d.board()->mark(b.scenes[2], edda) == Mark::Here && d.board()->mark(b.scenes[4], mara) == Mark::Mentioned && d.board()->mark(b.scenes[6], edda) == Mark::Here,
              QS("In the new project all three corrections are there, the one of the last moment, too"), filesIn(d.p()->folderPath() + notes).join(QLatin1Char(' ')));
        d.board()->setMark(b.scenes[7], edda, Mark::Here);
        d.w->closeProject();
        check(d.w->openProject(scrivener::scrivxIn(W + QS("/new/Other Road.scriv"))) && d.board()->mark(b.scenes[7], edda) == Mark::Here && d.board()->mark(b.scenes[6], edda) == Mark::Here,
              QS("... and when it is closed and opened again"));
        StoryWindow *again = d.open(QS("storyAppears"));
        check(again && again->appears()->model()->cellAt(again->appears()->model()->rowOf(b.scenes[7]), edda).isHere(), QS("... and in the table"));
        // and back
        saveAs(W + QS("/new/Back Again.qbx"));
        d.press(QS("saveAs"));
        check(until([&] { return d.p() && d.p()->title() == QS("Back Again"); }) && d.board()->mark(b.scenes[7], edda) == Mark::Here && filesIn(d.p()->folderPath() + notes).size() == 4, QS("... and back in Quillbinder's format"));
        // a canceled Save As: what waited is written into the project after all
        next(QString(), [&](QWidget *w) {
            check(soon(700, [&] { return filesIn(d.p()->folderPath() + notes).size() == 4; }), QS("(while the question is open nothing is written)"));
            w->close();
        });
        d.board()->setMark(b.scenes[8], edda, Mark::Here);
        d.press(QS("saveAs"));
        check(until([&] { return filesIn(d.p()->folderPath() + notes).size() == 5; }), QS("Save As is canceled: the correction goes into the project"));
        d.w->closeProject();
    }
    {
        QDir().mkpath(W + QS("/sealed"));
        const Book b = makeBook(W + QS("/sealed"));
        const QString edda = b.object.value(QS("Edda"));
        QString err;
        const auto made = crypto::projectkeys::create(QS("K7T2M"), QS("The Salt Road"));
        check(made.ok && crypto::projectkeys::writeFiles(b.folder, made.files, &err) && crypto::encryptFolder(b.folder, made.recipients, {}, &err, made.set), QS("(an encrypted project)"), err);
        Desk d(b.index);
        d.board()->setMark(b.scenes[2], edda, Mark::Here);
        const QString line = d.board()->addLine(QS("The stolen map"));
        d.board()->setNote(b.scenes[2], line, QS("Edda hides the map."));
        check(d.board()->flush(&err), QS("(written)"), err);
        bool plain = false;
        int seen = 0;
        QDirIterator it(b.folder + QS("/tooldata"), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QFile f(it.next());
            const QByteArray bytes = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
            ++seen;
            plain = plain || bytes.contains("here") || bytes.contains("hides") || bytes.contains("stolen") || bytes.trimmed().startsWith('{');
        }
        check(seen >= 3 && !plain, QS("In an encrypted project every one of these files is encrypted"), QString::number(seen));
        d.w->closeProject();
        check(d.w->openProject(b.index) && d.board()->mark(b.scenes[2], edda) == Mark::Here && d.board()->note(b.scenes[2], line) == QS("Edda hides the map."), QS("... and read again"));
        StoryWindow *s = d.open(QS("storyAppears"));
        check(s && s->appears()->model()->cellAt(s->appears()->model()->rowOf(b.scenes[0]), b.object.value(QS("Mara Holt"))).isHere(), QS("The names are found in encrypted texts, too"));
        d.w->closeProject();
    }
}

static void reader(const QString &W)
{
    const Book b = makeBook(W);
    Two t(W, b, Role::Reader);
    if (!t.ok)
        return;
    StoryWindow *s = t.open(t.b, QS("storyAppears"));
    click(s->appears()->table(), s->appears()->model()->rowOf(b.scenes[0]), 0);
    check(s->appears()->titleLabel()->text() == QS("The Ferry") && !s->appears()->findChild<QRadioButton *>(QS("appearsMentioned"))->isEnabled() && !s->appears()->findChild<ChipList *>(QS("appearsAlso"))->addButton()->isEnabled(), QS("A device that may only read sees the table and can correct nothing"));
    s->showTab(StoryWindow::PlotTab);
    check(!s->plot()->findChild<QToolButton *>(QS("plotNew"))->isEnabled(), QS("... and makes no plot line"));
    s->showTab(StoryWindow::TimeTab);
    s->time()->showScene(b.scenes[0]);
    check(!s->time()->findChild<QToolButton *>(QS("timeCalendar"))->isEnabled() && !s->time()->findChild<QPushButton *>(QS("timeSet"))->isEnabled(), QS("... and sets no date"));
}

static void look(const QString &W)
{
    const Book b = makeBook(W);
    Desk d(b.index);
    Board *board = d.board();
    const QString map = board->addLine(QS("The stolen map")), sisters = board->addLine(QS("The two sisters")), ledger = board->addLine(QS("The captain's ledgers"));
    const auto note = [&](int i, const QString &l, const QString &t) { board->setNote(b.scenes[i], l, t); };
    note(0, map, QS("Mara has the map in her coat and tells nobody."));
    note(2, map, QS("Jonas sees the empty tube in the lighthouse."));
    note(3, sisters, QS("Mara does not say that she has a sister. She laughs too loudly when he asks about the ring, and he notices it."));
    note(4, ledger, QS("Edda has seen both books."));
    note(5, sisters, QS("First mention of Lena."));
    note(10, map, QS("Lena hides it."));
    note(10, sisters, QS("The quarrel"));
    note(13, map, QS("The box"));
    note(15, ledger, QS("Mara reads the truth."));
    note(16, sisters, QS("Lena is back."));
    const auto at = [&](int i, int day, int minute, const QString &partOfDay = QString(), int lasts = 0) {
        SceneTime t;
        t.when.set = true;
        t.when.day = day;
        t.when.minute = minute;
        t.when.part = partOfDay;
        t.lasts = lasts;
        board->setTime(b.scenes[i], t);
    };
    at(0, 1, 8 * 60);
    at(1, 1, -1, QS("evening"));
    at(2, 1, -1, QS("evening"));
    at(3, 2, 10 * 60 + 30, {}, 2);
    at(4, 2, 11 * 60, {}, 3);
    at(5, 3, -1);
    at(6, 4, -1, QS("early"));
    at(7, 9, -1, QS("morning"));
    at(8, 9, -1, QS("noon"));
    at(10, -3650, -1, QS("night"));
    at(11, 10, -1);
    at(12, 11, -1, QS("morning"));
    StoryWindow *s = d.open(QS("storyPlot"));
    s->resize(1200, 760);
    click(s->plot()->table(), 4, 0);
    shot(s, QS("plot"));
    s->showTab(StoryWindow::TimeTab);
    s->time()->showScene(b.scenes[4]);
    shot(s, QS("time"));
    s->showTab(StoryWindow::AppearsTab);
    shot(s, QS("who"));
}

// German, on a tablet held upright
static void tablet(const QString &W)
{
    windowcare::setTabletMode(true);
    const Book b = makeBook(W);
    Desk d(b.index, QSize(784, 1180));
    StoryWindow *s = d.open(QS("storyAppears"));
    s->resize(784, 1180);
    QTest::qWait(80);
    click(s->appears()->table(), s->appears()->model()->rowOf(b.scenes[5]), 0);
    shot(s, QS("tablet-de"));
    check(s->minimumSizeHint().width() <= 750, QS("The window fits a tablet held upright"), QString::number(s->minimumSizeHint().width()));
    check(s->findChild<QTabWidget *>(QS("storyTabs"))->tabText(0) == QS("Wer kommt wo vor"), QS("The window is in German"), s->windowTitle());
    // every button and every row is wide enough for a finger
    QStringList small;
    for (QAbstractButton *x : s->appears()->findChildren<QAbstractButton *>())
        if (x->isVisible() && !x->objectName().isEmpty() && !x->objectName().startsWith(QS("qt_")) && (x->height() < 30 || x->width() < 30))
            small << QS("%1 %2x%3").arg(x->objectName()).arg(x->width()).arg(x->height());
    check(small.isEmpty() && s->appears()->table()->verticalHeader()->sectionSize(1) >= 30, QS("What is tapped is wide enough for a finger"), small.join(QS(", ")));
    next(QS("storyNamesDialog"), [](QWidget *w) {
        w->grab().save(outDir + QS("/v0116w-names-de.png"));
        check(w->minimumSizeHint().width() <= 750, QS("The dialog of the names fits, too"), QString::number(w->minimumSizeHint().width()));
        qobject_cast<QDialog *>(w)->reject();
    });
    QTest::mouseClick(s->appears()->findChild<QToolButton *>(QS("appearsNames")), Qt::LeftButton);
    d.w->closeProject();
}


// ---------------------------------------------------------------- the moments between

// The commit of one device is there, and the other one does not know it yet: a few milliseconds, or as long as its window is busy. What is changed in
// that moment comes second, and nothing of the first may go. (Found by "two" on a busy Windows machine: once in 300 tries.)
static void moment(const QString &W)
{
    const Book b = makeBook(W);
    const QString edda = b.object.value(QS("Edda")), lena = b.object.value(QS("Lena Holt"));
    const auto fileOf = [](const QString &scene) { return QS("tooldata/who-appears/s-%1.json").arg(scene); };
    const auto read = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
    const auto write = [](const QString &path, const QByteArray &bytes) { QDir().mkpath(QFileInfo(path).absolutePath()); QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(); };
    const auto marked = [&](const QString &scene, const QString &ofEdda, const QString &ofLena) {
        QJsonObject m;
        if (!ofEdda.isEmpty())
            m.insert(edda, ofEdda);
        if (!ofLena.isEmpty())
            m.insert(lena, ofLena);
        return QJsonDocument(QJsonObject{{QS("format"), 1}, {QS("scene"), scene}, {QS("marks"), m}}).toJson(QJsonDocument::Compact);
    };
    const auto marksIn = [&](const QString &folder, const QString &scene) {
        const QJsonObject m = QJsonDocument::fromJson(read(folder + QLatin1Char('/') + fileOf(scene))).object().value(QS("marks")).toObject();
        return m.value(edda).toString() + QLatin1Char(' ') + m.value(lena).toString();
    };

    // ---- the window hears of its own change when the other device's, made from it, is in the folder already (both were placed in one go)
    {
        Desk d(b.index);
        Board *x = d.board();
        const QString map = x->addLine(QS("The Map")), road = x->addLine(QS("The Road"));
        const QString rel = QS("tooldata/plot-grid/s-%1.json").arg(b.scenes[5]), full = b.folder + QLatin1Char('/') + rel;
        x->setNote(b.scenes[5], map, QS("Words of this device."));
        check(x->flush(), QS("(written)"));
        QJsonObject o = QJsonDocument::fromJson(read(full)).object(), n = o.value(QS("notes")).toObject();
        n.insert(road, QS("Words of the other one."));
        o.insert(QS("notes"), n);
        check(!n.value(map).toString().isEmpty() && write(full, QJsonDocument(o).toJson()), QS("(the other device's is there)"));
        x->readAgain({rel}, true);
        x->readAgain({rel});
        check(x->note(b.scenes[5], map) == QS("Words of this device.") && x->note(b.scenes[5], road) == QS("Words of the other one."), QS("The word of an own change comes late: the other device's note stays"), x->note(b.scenes[5], road));
        check(x->flush() && read(full).contains("Words of the other one."), QS("... also in the file"));
        x->setNote(b.scenes[5], road, QString());
        check(x->flush() && !read(full).contains("Words of the other one.") && read(full).contains("Words of this device."), QS("... until it is deleted here"));
        d.w->closeProject();
    }

    Two t(W, b);
    if (!t.ok)
        return;
    {
        Board *x = t.a.board();
        const QString scene = b.scenes[4], full = t.a.folder + QLatin1Char('/') + fileOf(scene);
        x->setMark(scene, edda, Mark::Here);
        check(x->flush(), QS("(handed to the host)")); // (on its way: the file is not there yet)
        x->setMark(scene, edda, Mark::Mentioned);
        check(x->flush() && write(full, marked(scene, QS("here"), QS("here"))), QS("(and once more)"));
        x->readAgain({fileOf(scene)}, true);
        x->readAgain({fileOf(scene)});
        check(x->mark(scene, edda) == Mark::Mentioned && x->mark(scene, lena) == Mark::Here, QS("The same while a second change is on its way: both are there"), QS("%1 %2").arg(int(x->mark(scene, edda))).arg(int(x->mark(scene, lena))));
        check(until([&] { return !x->isDirty() && marksIn(t.a.folder, scene).startsWith(QS("mentioned")) && marksIn(t.b.folder, scene).startsWith(QS("mentioned")); }, 15000), QS("... and the second one arrives"), marksIn(t.b.folder, scene));
    }

    // ---- the host has the change of one device, and the other one hands in its own before it hears of that
    HostSession *host = t.a.svc->hostSession(t.uuid);
    const auto handIn = [](const Two::Device &d, const QString &uuid, const QString &path, const QByteArray &bytes) {
        proto::Unit u;
        u.name = classify(path).resource;
        proto::FileOp f;
        f.path = path;
        f.hash = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
        f.size = bytes.size();
        u.files << f;
        return !d.svc->clientSession(uuid)->submit({u}, {{f.hash, bytes}}).isEmpty();
    };
    // `second` hands in `bytes` in the moment in which the host has a commit of `first`
    const auto between = [&](const Two::Device &first, const Two::Device &second, const QString &path, const QByteArray &bytes, const std::function<void()> &start) {
        QObject ctx;
        bool in = false;
        QObject::connect(host, &HostSession::committed, &ctx, [&](qint64, const QString &, const QString &actor) {
            if (!in && actor == first.id->deviceId())
                in = handIn(second, t.uuid, path, bytes);
        });
        start();
        return until([&] { return in; });
    };
    {
        const QString scene = b.scenes[7];
        check(between(t.b, t.a, fileOf(scene), marked(scene, QS("here"), QString()), [&] { t.b.board()->setMark(scene, lena, Mark::Here); }), QS("(the device that hosts comes second)"));
        check(until([&] { return marksIn(t.a.folder, scene) == QS("here here") && marksIn(t.b.folder, scene) == QS("here here"); }, 15000), QS("The device that hosts changes the same file in that moment: both changes are there"),
              marksIn(t.a.folder, scene) + QS(" / ") + marksIn(t.b.folder, scene));
    }
    {
        const QString scene = b.scenes[8];
        check(between(t.a, t.b, fileOf(scene), marked(scene, QString(), QS("here")), [&] { t.a.board()->setMark(scene, edda, Mark::Here); }), QS("(the other device comes second)"));
        check(until([&] { return marksIn(t.a.folder, scene) == QS("here here") && marksIn(t.b.folder, scene) == QS("here here"); }, 15000), QS("... and so does the other device"),
              marksIn(t.a.folder, scene) + QS(" / ") + marksIn(t.b.folder, scene));
    }
    {   // ... and once more in the moment in which both were brought together: that commit is one of the device that hosts, and its window does not know it yet
        const QString scene = b.scenes[10], mara = b.object.value(QS("Mara Holt"));
        QObject ctx;
        bool in = false;
        QObject::connect(host, &HostSession::committed, &ctx, [&](qint64, const QString &, const QString &actor) {
            if (in || actor != t.a.id->deviceId())
                return;
            QJsonObject o = QJsonDocument::fromJson(marked(scene, QS("here"), QString())).object(), m = o.value(QS("marks")).toObject();
            m.insert(mara, QS("here"));
            o.insert(QS("marks"), m);
            in = handIn(t.a, t.uuid, fileOf(scene), QJsonDocument(o).toJson(QJsonDocument::Compact));
        });
        check(between(t.b, t.a, fileOf(scene), marked(scene, QS("here"), QString()), [&] { t.b.board()->setMark(scene, lena, Mark::Here); }) && until([&] { return in; }), QS("(three changes, each in the moment of the one before)"));
        const auto all = [&](const QString &folder) {
            const QJsonObject m = QJsonDocument::fromJson(read(folder + QLatin1Char('/') + fileOf(scene))).object().value(QS("marks")).toObject();
            return m.size() == 3 && m.contains(mara) && m.contains(edda) && m.contains(lena);
        };
        check(until([&] { return all(t.a.folder) && all(t.b.folder); }, 15000), QS("A third change comes while two are brought together: all three are there"), QString::fromUtf8(read(t.a.folder + QLatin1Char('/') + fileOf(scene))));
    }
    {   // what was there before: each changes one of the two (before, the older of the two values stood, and the window sent its own every half second)
        const QString scene = b.scenes[9];
        t.a.board()->setMark(scene, edda, Mark::Mentioned);
        t.a.board()->setMark(scene, lena, Mark::Mentioned);
        check(until([&] { return marksIn(t.b.folder, scene) == QS("mentioned mentioned") && t.b.board()->mark(scene, lena) == Mark::Mentioned; }, 15000), QS("(both have the scene)"));
        QTest::qWait(300);
        const qint64 seq = host->seq();
        check(between(t.a, t.b, fileOf(scene), marked(scene, QS("mentioned"), QS("not")), [&] { t.a.board()->setMark(scene, edda, Mark::Here); }), QS("(the other device comes second)"));
        check(until([&] { return marksIn(t.a.folder, scene) == QS("here not") && marksIn(t.b.folder, scene) == QS("here not"); }, 15000), QS("Each changes another mark of the same scene: both changes stand"),
              marksIn(t.a.folder, scene) + QS(" / ") + marksIn(t.b.folder, scene));
        QTest::qWait(1500);
        check(host->seq() <= seq + 4, QS("... and then there is quiet"), QString::number(host->seq() - seq));
    }
    {   // a file that is no story table: a character's sheet (the fault was there since 0.111.0)
        QString path;
        const QDir objects(t.a.folder + QS("/objects"));
        for (const QString &kind : objects.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (objects.exists(kind + QLatin1Char('/') + edda + QS(".json")))
                path = QS("objects/") + kind + QLatin1Char('/') + edda + QS(".json");
        const auto with = [&](const QString &name) {
            QJsonObject o = QJsonDocument::fromJson(read(t.a.folder + QLatin1Char('/') + path)).object();
            o.insert(QS("name"), name);
            return QJsonDocument(o).toJson();
        };
        check(!path.isEmpty(), QS("(the sheet of Edda)"));
        const QByteArray here = with(QS("Edda of the Desk")), there = with(QS("Edda of the Tablet"));
        check(between(t.b, t.a, path, here, [&] { handIn(t.b, t.uuid, path, there); }), QS("(the device that hosts comes second)"));
        QByteArray stands, other;
        check(until([&] {
            const QList<Conflict> l = questionsIn(t.a.folder);
            stands = read(t.a.folder + QLatin1Char('/') + path);
            return l.size() == 1 && readOther(t.a.folder, l.first(), &other) && ((stands.contains("of the Tablet") && other.contains("of the Desk")) || (stands.contains("of the Desk") && other.contains("of the Tablet")));
        }, 15000), QS("A character's sheet, saved on both in that moment: none of the two is lost, the writer is asked"), QS("%1 questions; ").arg(questionsIn(t.a.folder).size()) + QString::fromUtf8(stands.left(300)));
    }
}

int main(int argc, char **argv)
{
    return storyMain(argc, argv, {{"names", names}, {"table", table}, {"corrected", corrected}, {"pointers", pointers}, {"alive", alive}, {"dialog", dialog}, {"safe", safe}, {"two", two}, {"moment", moment}, {"kept", kept}, {"reader", reader}, {"look-dark", look}, {"tablet-de", tablet}});
}
