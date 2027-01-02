// 0.116.0: the plot grid. The plot lines and their dialog, a note in a cell with the keyboard, the mouse, the pen and a finger, the fields beside the
// table, a dropped line, moving and deleting lines, two devices, and that no text changes.
//
//   xvfb-run -a ./qb_v0116g_tests /tmp/shots       (QB_STORY_PART=lines|notes|...: one part)
// Exit code = number of failed checks.
static const char *kSuite = "v0116g";
#include <QProcess>
#include <QSignalSpy>
#include "v0116_two.h"

static QPlainTextEdit *cellEditor(PlotPage *g) { return g->cellEditor(); }
static QString noteFile(const Book &b, int scene) { return b.folder + QS("/tooldata/plot-grid/s-%1.json").arg(b.scenes.at(scene)); }
static QStringList lineNames(PlotPage *g)
{
    QStringList l;
    for (const PlotLine &x : g->model()->lines())
        l << x.name;
    return l;
}
// a double click of a hand: two clicks with time between them
static void twice(QWidget *w, const QPoint &p)
{
    QTest::mouseClick(w, Qt::LeftButton, {}, p);
    QTest::qWait(60);
    QTest::mousePress(w, Qt::LeftButton, {}, p);
    QTest::mouseRelease(w, Qt::LeftButton, {}, p);
    QTest::mouseDClick(w, Qt::LeftButton, {}, p);
    QTest::qWait(40);
}

// ---------------------------------------------------------------- the plot lines

static void lines(const QString &W)
{
    const Book b = makeBook(W);
    const QByteArray before = textsOf(b.folder);
    Desk d(b.index);
    StoryWindow *s = d.open(QS("storyPlot"));
    check(s && s->tab() == StoryWindow::PlotTab && s->isVisible(), QS("Project > Plot Grid opens the window"));
    if (!s)
        return;
    PlotPage *g = s->plot();
    Board *board = d.board();
    shot(s, QS("empty"));
    check(g->model()->columnCount() == 0 && g->model()->rowCount() == 24, QS("Without a plot line: the scenes, and what to do"));
    auto *make = g->findChild<QToolButton *>(QS("plotNew"));
    // the dialog: no name, no line
    next(QS("plotLineDialog"), [](QWidget *w) {
        auto *l = qobject_cast<LineDialog *>(w);
        auto *ok = l->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        check(!ok->isEnabled(), QS("A plot line needs a name"));
        QTest::keyClicks(l->nameField(), QS("The stolen map"));
        l->aboutField()->setPlainText(QS("Who has it, and who knows"));
        check(ok->isEnabled(), QS("... with one it can be made"));
        ok->click();
    });
    QTest::mouseClick(make, Qt::LeftButton);
    check(lineNames(g) == QStringList{QS("The stolen map")} && board->lines().first().about == QS("Who has it, and who knows"), QS("\"New Plot Line...\": a column with its name"), lineNames(g).join(QLatin1Char('|')));
    next(QS("plotLineDialog"), [](QWidget *w) { qobject_cast<QDialog *>(w)->reject(); });
    QTest::mouseClick(make, Qt::LeftButton);
    check(board->lines().size() == 1, QS("Cancel makes none"));
    for (const QString &n : {QS("The two sisters"), QS("The ledger")}) {
        next(QS("plotLineDialog"), [n](QWidget *w) {
            QTest::keyClicks(qobject_cast<LineDialog *>(w)->nameField(), n);
            QTest::keyClick(qobject_cast<LineDialog *>(w)->nameField(), Qt::Key_Return);
        });
        QTest::mouseClick(make, Qt::LeftButton);
    }
    const QList<PlotLine> all = board->lines();
    check(all.size() == 3 && all.at(0).color != all.at(1).color && all.at(1).color != all.at(2).color && all.at(0).color != all.at(2).color, QS("Each new line has a color of its own"));
    check(g->table()->currentIndex().column() == 2, QS("... and the new one is chosen"), QS("%1 %2").arg(g->table()->currentIndex().row()).arg(g->table()->currentIndex().column()));
    // the menu of a line: a click on its name
    bool left = true, right = true;
    QStringList entries;
    nextMenu(QS("Cancel"), &left, &entries);
    clickTop(g->table(), 0);
    check(soon(60, [&] { return entries.size() == 4 && entries.first().startsWith(QS("Name, Color")); }), QS("A click on a line's name opens its menu"), entries.join(QLatin1Char('|')));
    nextMenu(QS("Move to the Left"), &left);
    clickTop(g->table(), 0);
    check(!left, QS("The first line cannot go to the left"));
    nextMenu(QS("Move to the Right"), &right);
    clickTop(g->table(), 0);
    check(soon(60, [&] { return right && lineNames(g) == QStringList{QS("The two sisters"), QS("The stolen map"), QS("The ledger")}; }), QS("\"Move to the Right\""), lineNames(g).join(QLatin1Char('|')));
    nextMenu(QS("Name, Color, and Description..."));
    next(QS("plotLineDialog"), [](QWidget *w) {
        auto *l = qobject_cast<LineDialog *>(w);
        check(l->nameField()->text() == QS("The ledger"), QS("(the dialog has the line)"));
        l->nameField()->selectAll();
        QTest::keyClicks(l->nameField(), QS("The captain's books"));
        l->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    clickTop(g->table(), 2);
    until([&] { return lineNames(g).last() == QS("The captain's books"); }, 2000);
    check(lineNames(g).last() == QS("The captain's books") && board->lines().last().id == all.last().id, QS("A line gets another name"), lineNames(g).join(QLatin1Char('|')));
    // deleting one
    board->setNote(b.scenes[0], all[1].id, QS("Lena is not named."));
    board->setNote(b.scenes[16], all[1].id, QS("Lena is back."));
    board->setNote(b.scenes[16], all[0].id, QS("She has the map."));
    QString asked;
    nextMenu(QS("Delete Plot Line..."));
    next(QString(), [&](QWidget *w) {
        if (auto *m = qobject_cast<QMessageBox *>(w)) {
            asked = m->text();
            m->button(QMessageBox::Cancel) ? m->button(QMessageBox::Cancel)->click() : m->reject();
        } else {
            w->close();
        }
    });
    clickTop(g->table(), 0);
    check(soon(100, [&] { return asked.contains(QS("2 scenes")) && asked.contains(QS("The two sisters")) && board->lines().size() == 3; }), QS("Deleting a line asks first, and says in how many scenes it has notes"), asked);
    nextMenu(QS("Delete Plot Line..."));
    next(QString(), [&](QWidget *w) {
        for (QAbstractButton *x : w->findChildren<QAbstractButton *>())
            if (x->text().remove(QLatin1Char('&')) == QS("Delete Plot Line")) {
                x->click();
                return;
            }
        check(false, QS("(the button)"));
        w->close();
    });
    clickTop(g->table(), 0);
    until([&] { return lineNames(g).size() == 2; }, 2000);
    check(lineNames(g) == QStringList{QS("The stolen map"), QS("The captain's books")} && board->note(b.scenes[16], all[1].id).isEmpty() && board->note(b.scenes[16], all[0].id) == QS("She has the map."),
          QS("... then it goes with its notes, the others stay"), lineNames(g).join(QLatin1Char('|')));
    auto *undo = s->findChild<QAction *>(QS("storyUndo"));
    check(undo && undo->isEnabled(), QS("(Undo can act)"));
    undo->trigger();
    QTest::qWait(60);
    check(lineNames(g).size() == 3 && lineNames(g).first() == QS("The two sisters") && board->note(b.scenes[0], all[1].id) == QS("Lena is not named.") && board->note(b.scenes[16], all[1].id) == QS("Lena is back."),
          QS("Undo brings the line back with its notes, in its place"), lineNames(g).join(QLatin1Char('|')));
    auto *redo = s->findChild<QAction *>(QS("storyRedo"));
    redo->trigger();
    check(soon(60, [&] { return lineNames(g).size() == 2; }), QS("... and Redo takes it away again"));
    undo->trigger();
    check(board->flush(), QS("(written)"));
    d.w->closeProject();
    check(d.w->openProject(b.index) && d.board()->lines().size() == 3 && d.board()->lines().first().name == QS("The two sisters") && d.board()->note(b.scenes[16], all[1].id) == QS("Lena is back."),
          QS("Lines, order, and notes are there after the book is opened again"));
    d.w->closeProject();
    check(textsOf(b.folder) == before, QS("No text, no note of a document, and no binder entry changed"));
}

// ---------------------------------------------------------------- a note in a cell

static void notes(const QString &W)
{
    const Book b = makeBook(W);
    const QByteArray before = textsOf(b.folder);
    Desk d(b.index);
    Board *board = d.board();
    const QString map = board->addLine(QS("The stolen map")), sisters = board->addLine(QS("The two sisters"));
    StoryWindow *s = d.open(QS("storyPlot"));
    PlotPage *g = s->plot();
    PlotModel *m = g->model();
    StoryTable *t = g->table();
    QWidget *v = t->viewport();
    const auto row = [&](int scene) { return m->rowOf(b.scenes[scene]); };
    // the mouse
    click(t, row(0), 0);
    check(g->scene() == b.scenes[0] && !cellEditor(g) && g->titleLabel()->text() == QS("The Ferry"), QS("A click chooses the scene, and nothing is open"));
    QTest::qWait(QApplication::doubleClickInterval() + 60);
    click(t, row(1), 1);
    twice(v, cellAt(t, row(1), 1));
    QPlainTextEdit *e = cellEditor(g);
    check(e != nullptr, QS("A double click opens the cell"));
    if (!e)
        return;
    QTest::keyClicks(e, QS("Mara writes to Lena"));
    QTest::keyClick(e, Qt::Key_Return, Qt::ShiftModifier);
    QTest::keyClicks(e, QS("and tears it up."));
    shot(s, QS("typing"));
    QTest::keyClick(e, Qt::Key_Return);
    check(soon(40, [&] { return board->note(b.scenes[1], sisters) == QS("Mara writes to Lena\nand tears it up.") && !cellEditor(g); }), QS("Shift+Enter begins a new line, Enter keeps the note"), board->note(b.scenes[1], sisters));
    check(until([&] { return QFileInfo::exists(noteFile(b, 1)); }, 3000), QS("... and it is in the project at once"));
    check(g->noteField(sisters)->toPlainText() == QS("Mara writes to Lena\nand tears it up."), QS("... and in the field beside the table"));
    // typing opens the cell
    click(t, row(3), 0);
    t->setFocus();
    QTest::keyClick(t, Qt::Key_J);
    e = cellEditor(g);
    check(e != nullptr, QS("Typing opens the cell"));
    if (!e)
        return;
    QTest::keyClicks(e, QS("onas has seen it"));
    QTest::keyClick(e, Qt::Key_Tab);
    check(soon(40, [&] { return board->note(b.scenes[3], map).endsWith(QS("onas has seen it")); }), QS("... with what was typed"), board->note(b.scenes[3], map));
    if (QPlainTextEdit *more = cellEditor(g)) {
        check(t->currentIndex().column() == 1, QS("Tab goes on to the next line of the plot"));
        QTest::keyClick(more, Qt::Key_Escape);
    } else {
        check(false, QS("Tab goes on to the next line of the plot"));
    }
    QTest::qWait(40);
    // Esc
    t->setCurrentIndex(m->index(row(3), 0));
    t->setFocus();
    QTest::keyClick(t, Qt::Key_F2);
    e = cellEditor(g);
    check(e && e->toPlainText().endsWith(QS("onas has seen it")), QS("F2 opens the note that is there"));
    if (e) {
        QTest::keyClicks(e, QS(" WRONG"));
        QTest::keyClick(e, Qt::Key_Escape);
    }
    check(soon(40, [&] { return !board->note(b.scenes[3], map).contains(QS("WRONG")) && s->isVisible(); }), QS("Esc leaves it as it was, and the window stays"));
    // an edit that is under way when the writer clicks elsewhere or goes to another page
    t->setCurrentIndex(m->index(row(4), 0));
    t->setFocus();
    QTest::keyClick(t, Qt::Key_F2);
    if (QPlainTextEdit *x = cellEditor(g))
        QTest::keyClicks(x, QS("The captain wants it."));
    click(t, row(6), 1);
    check(soon(40, [&] { return board->note(b.scenes[4], map) == QS("The captain wants it."); }), QS("A click on another cell keeps what was typed"), board->note(b.scenes[4], map));
    t->setCurrentIndex(m->index(row(6), 1));
    QTest::keyClick(t, Qt::Key_F2);
    if (QPlainTextEdit *x = cellEditor(g))
        QTest::keyClicks(x, QS("No word of her."));
    s->showTab(StoryWindow::AppearsTab);
    check(soon(40, [&] { return board->note(b.scenes[6], sisters) == QS("No word of her."); }), QS("... and so does another page of the window"), board->note(b.scenes[6], sisters));
    s->showTab(StoryWindow::PlotTab);
    // a finger: the first tap chooses, the next one opens
    t->clearSelection();
    t->setCurrentIndex(m->index(row(0), 0));
    QTest::qWait(QApplication::doubleClickInterval() + 60);
    t->scrollTo(m->index(row(7), 0));
    penTap(v, cellAt(t, row(7), 0));
    check(g->scene() == b.scenes[7] && !cellEditor(g), QS("The pen: a tap chooses"));
    QTest::qWait(QApplication::doubleClickInterval() + 120);
    penTap(v, cellAt(t, row(7), 0));
    QTest::qWait(QApplication::doubleClickInterval() + 120);
    e = cellEditor(g);
    check(e != nullptr, QS("... and a tap on the chosen cell opens it"));
    if (e) {
        QTest::keyClicks(e, QS("They look for it here."));
        penTap(v, cellAt(t, row(8), 1));
        QTest::qWait(40);
    }
    check(board->note(b.scenes[7], map) == QS("They look for it here."), QS("... and a tap elsewhere keeps the note"), board->note(b.scenes[7], map));
    // the field beside the table
    g->showScene(b.scenes[10]);
    QPlainTextEdit *f = g->noteField(map);
    f->setFocus();
    QTest::keyClicks(f, QS("Lena hides it."));
    check(until([&] { return board->note(b.scenes[10], map) == QS("Lena hides it."); }, 3000), QS("The field beside the table: kept a moment after the typing"), board->note(b.scenes[10], map));
    QTest::keyClicks(f, QS(" In the clock."));
    g->showScene(b.scenes[11]);
    check(board->note(b.scenes[10], map) == QS("Lena hides it. In the clock.") && g->noteField(map)->toPlainText().isEmpty() && board->note(b.scenes[11], map).isEmpty(), QS("... and at once when another scene is chosen, for the right scene"), board->note(b.scenes[10], map));
    // the menu of a cell
    bool can = false;
    nextMenu(QS("Delete the Note"), &can);
    emit t->customContextMenuRequested(cellAt(t, row(10), 0));
    check(soon(40, [&] { return can && board->note(b.scenes[10], map).isEmpty(); }), QS("The menu of a cell: \"Delete the Note\""));
    s->findChild<QAction *>(QS("storyUndo"))->trigger();
    check(board->note(b.scenes[10], map) == QS("Lena hides it. In the clock."), QS("... and Undo brings it back"));
    nextMenu(QS("Write a Note"), &can);
    emit t->customContextMenuRequested(cellAt(t, row(12), 1));
    check(soon(60, [&] { return can && cellEditor(g); }), QS("... and \"Write a Note\" opens it, without a double click or a key"));
    if (QPlainTextEdit *x = cellEditor(g))
        QTest::keyClick(x, Qt::Key_Escape);
    // the row of a chapter has no cells
    const int folder = m->rowOf(b.chapters[2]);
    check(!(m->flags(m->index(folder, 0)) & Qt::ItemIsEditable), QS("The row of a chapter takes no note"));
    // what both changed
    check(noteOfBoth(QS("a"), QS("a b"), QS("a")) == QS("a b") && noteOfBoth(QS("a"), QS("a"), QS("c")) == QS("c") && noteOfBoth(QS("a"), QS("a b"), QS("a c")) == QS("a c\na b") && noteOfBoth(QS("a"), QString(), QS("a c")) == QS("a c")
              && noteOfBoth(QS("a"), QS("a b"), QString()) == QS("a b"),
          QS("A note that two devices changed keeps the words of both"));
    d.w->closeProject();
    check(textsOf(b.folder) == before, QS("No text, no note of a document, and no binder entry changed"));
}

// ---------------------------------------------------------------- what is seen in it

static void look(const QString &W)
{
    const Book b = makeBook(W);
    Desk d(b.index);
    Board *board = d.board();
    const QString map = board->addLine(QS("The stolen map"), QColor(0x2f, 0x6f, 0xb5)), sisters = board->addLine(QS("The two sisters"), QColor(0xb5, 0x4a, 0x7a)), ledger = board->addLine(QS("The captain's books"), QColor(0x3c, 0x8c, 0x5a));
    const auto note = [&](int i, const QString &l, const QString &t) { board->setNote(b.scenes[i], l, t); };
    note(0, map, QS("Mara asks the captain about a map, and he says nothing."));
    note(3, map, QS("Jonas has seen it, ten years ago, and does not say where."));
    note(4, map, QS("The captain wants it."));
    note(4, ledger, QS("Edda has seen both books."));
    note(5, sisters, QS("First mention of Lena."));
    note(10, map, QS("Lena hides it."));
    note(10, sisters, QS("The quarrel"));
    note(13, map, QS("The box"));
    note(15, ledger, QS("Mara reads the truth."));
    note(16, sisters, QS("Lena is back."));
    d.p()->item(b.scenes[4])->synopsis = QS("Edda finds the second ledger and keeps quiet.");
    StoryWindow *s = d.open(QS("storyPlot"));
    PlotPage *g = s->plot();
    PlotModel *m = g->model();
    const auto row = [&](int scene) { return m->rowOf(b.scenes[scene]); };
    // dropped, and back
    const Course &c = m->course(2);
    check(c.count == 2 && c.longest == 10 && c.state.value(row(9)) == Course::Away && c.label.size() == 1, QS("The ledger is dropped for ten scenes: marked until it comes back"), QS("%1 %2").arg(c.count).arg(c.longest));
    check(m->course(0).state.value(row(1)) == Course::Between && m->course(0).state.value(row(17)) == Course::Nothing, QS("A short pause is a thin line, after the last note there is nothing"));
    check(m->course(0).state.value(row(7)) == Course::Away && m->course(0).longest == 5, QS("Five scenes without the map: marked as well"), QString::number(m->course(0).longest));
    auto *gap = g->findChild<QSpinBox *>(QS("plotGap"));
    gap->setValue(6);
    check(m->course(0).state.value(row(7)) == Course::Between && m->course(2).state.value(row(9)) == Course::Away, QS("\"Mark dropped lines from: 6 scenes\""));
    gap->setValue(5);
    click(g->table(), row(4), 2);
    check(g->findChild<QLabel *>(QS("plotSynopsis"))->text().contains(QS("second ledger")), QS("The panel shows the synopsis"));
    const ChipList *people = g->findChild<ChipList *>(QS("plotPeople"));
    check(people->chips().size() == 2, QS("... and who is in the scene"), QString::number(people->chips().size()));
    shot(s, QS("grid"));
    // only the scenes with notes
    auto *only = g->findChild<QCheckBox *>(QS("plotOnlyNoted"));
    QTest::mouseClick(only, Qt::LeftButton, {}, QPoint(10, only->height() / 2));
    int scenes = 0;
    for (const Row &r : m->rows())
        scenes += r.number > 0 ? 1 : 0;
    check(only->isChecked() && scenes == 8, QS("\"Only scenes with notes\": eight scenes are left"), QString::number(scenes));
    check(m->course(2).longest == 10 && !m->course(2).label.isEmpty() && m->course(2).label.constBegin().value() == 10, QS("... and a pause still counts all the scenes"), QString::number(m->course(2).longest));
    shot(s, QS("only"));
    // the window remembers
    d.w->closeProject();
    check(d.w->openProject(b.index), QS("(opened again)"));
    s = d.open(QS("storyPlot"));
    check(s->plot()->findChild<QCheckBox *>(QS("plotOnlyNoted"))->isChecked(), QS("The view is as it was left"));
    only = s->plot()->findChild<QCheckBox *>(QS("plotOnlyNoted"));
    only->setChecked(false);
    // a scene in the Trash keeps its notes, and has them again
    Project *p = d.p();
    g = s->plot();
    BinderItem *home = p->item(b.scenes[16])->parent;
    p->model()->moveToTrash({p->item(b.scenes[16])});
    check(until([&] { return g->model()->rowOf(b.scenes[16]) < 0; }, 5000) && g->model()->course(1).count == 2, QS("A scene in the Trash leaves the grid"));
    p->model()->moveItems({p->item(b.scenes[16])}, home, 1);
    check(until([&] { return g->model()->rowOf(b.scenes[16]) >= 0; }, 5000) && d.board()->note(b.scenes[16], sisters) == QS("Lena is back."), QS("... and has its note again when it comes back"));
    // the document opens from here
    g->showScene(b.scenes[4]);
    emit g->openDocumentRequested(b.scenes[4]);
    check(until([&] { return editorOf(d.w.get()) && editorOf(d.w.get())->toPlainText().startsWith(QS("The captain had lied")); }, 3000), QS("\"Open\" shows the scene in the main window"));
    d.w->closeProject();
}

// ---------------------------------------------------------------- two devices

static void two(const QString &W)
{
    const Book b = makeBook(W);
    Two t(W, b);
    if (!t.ok)
        return;
    StoryWindow *sa = t.open(t.a, QS("storyPlot")), *sb = t.open(t.b, QS("storyPlot"));
    Board *a = t.a.board(), *c = t.b.board();
    const QString map = a->addLine(QS("The stolen map"));
    check(until([&] { return sb->plot()->model()->lines().size() == 1; }, 15000), QS("A new line is a column on the other device"));
    a->setNote(b.scenes[0], map, QS("Mara asks."));
    check(until([&] { return c->note(b.scenes[0], map) == QS("Mara asks."); }, 15000), QS("A note of one device is on the other"));
    // both add a line at the same moment
    const QString sisters = a->addLine(QS("The two sisters")), ledger = c->addLine(QS("The ledger"));
    check(until([&] { return a->lines().size() == 3 && c->lines().size() == 3; }, 15000), QS("Both add a line at the same moment: three lines on both"), QS("%1 %2").arg(a->lines().size()).arg(c->lines().size()));
    // the same note on both while somebody types in the cell
    StoryTable *tb = sb->plot()->table();
    tb->setCurrentIndex(sb->plot()->model()->index(sb->plot()->model()->rowOf(b.scenes[2]), 0));
    tb->edit(tb->currentIndex());
    QPlainTextEdit *e = cellEditor(sb->plot());
    const QString first = sb->plot()->model()->lines().first().id;
    check(e != nullptr, QS("(somebody types on the tablet)"));
    if (e)
        QTest::keyClicks(e, QS("Words of the tablet"));
    a->setNote(b.scenes[2], first, QS("Words of the desk"));
    until([&] { return c->note(b.scenes[2], first) == QS("Words of the desk"); }, 15000);
    check(e && cellEditor(sb->plot()) == e && e->toPlainText() == QS("Words of the tablet"), QS("A note from elsewhere does not touch what is being typed"));
    if (e)
        QTest::keyClick(e, Qt::Key_Return);
    const QString both = QS("Words of the desk\nWords of the tablet");
    check(until([&] { return a->note(b.scenes[2], first) == both && c->note(b.scenes[2], first) == both; }, 15000), QS("... and then the words of both are there, on both"), a->note(b.scenes[2], first) + QS(" / ") + c->note(b.scenes[2], first));
    // the same cell at the same moment
    a->setNote(b.scenes[5], map, QS("desk"));
    c->setNote(b.scenes[5], map, QS("tablet"));
    const auto has = [&](Board *x) { return x->note(b.scenes[5], map).contains(QS("desk")) && x->note(b.scenes[5], map).contains(QS("tablet")); };
    check(until([&] { return has(a) && has(c) && a->note(b.scenes[5], map) == c->note(b.scenes[5], map); }, 15000), QS("The same cell at the same moment: the words of both, on both"), a->note(b.scenes[5], map) + QS(" / ") + c->note(b.scenes[5], map));
    // one deletes a line while the other notes something for it
    a->removeLine(map);
    c->setNote(b.scenes[8], map, QS("A late word about the map"));
    check(until([&] { return a->note(b.scenes[8], map) == QS("A late word about the map") && c->note(b.scenes[8], map) == QS("A late word about the map"); }, 15000), QS("A line is deleted while the other device notes something for it: the note stays"));
    const auto lost = [](Board *x, const QString &id) {
        const QList<PlotLine> all = x->lines();
        return std::any_of(all.begin(), all.end(), [&](const PlotLine &l) { return l.id == id; });
    };
    check(until([&] { return lost(a, map) && lost(c, map); }, 15000), QS("... and can be seen: the column is there for it"));
    Q_UNUSED(sa)
    Q_UNUSED(sisters)
    Q_UNUSED(ledger)
}

// ---------------------------------------------------------------- German, on a tablet held upright

static void tablet(const QString &W)
{
    windowcare::setTabletMode(true);
    const Book b = makeBook(W);
    Desk d(b.index, QSize(784, 1180));
    Board *board = d.board();
    const QString map = board->addLine(QS("Die gestohlene Karte"), QColor(0x2f, 0x6f, 0xb5)), sisters = board->addLine(QS("Die beiden Schwestern"), QColor(0xb5, 0x4a, 0x7a));
    board->addLine(QS("Die Bücher des Kapitäns"), QColor(0x3c, 0x8c, 0x5a));
    board->setNote(b.scenes[0], map, QS("Mara fragt den Kapitän nach einer Karte, und er schweigt."));
    board->setNote(b.scenes[5], sisters, QS("Lena wird zum ersten Mal genannt."));
    board->setNote(b.scenes[10], map, QS("Lena versteckt sie."));
    StoryWindow *s = d.open(QS("storyPlot"));
    s->resize(784, 1180);
    QTest::qWait(80);
    click(s->plot()->table(), s->plot()->model()->rowOf(b.scenes[5]), 1);
    shot(s, QS("tablet-de"));
    check(s->minimumSizeHint().width() <= 750, QS("The window fits a tablet held upright"), QString::number(s->minimumSizeHint().width()));
    QStringList small;
    for (QAbstractButton *x : s->plot()->findChildren<QAbstractButton *>())
        if (x->isVisible() && !x->objectName().isEmpty() && !x->objectName().startsWith(QS("qt_")) && (x->height() < 30 || x->width() < 30))
            small << QS("%1 %2x%3").arg(x->objectName()).arg(x->width()).arg(x->height());
    check(small.isEmpty(), QS("What is tapped is wide enough for a finger"), small.join(QS(", ")));
    d.w->closeProject();
}

// ---------------------------------------------------------------- the folder of a sync program

// Not shared with Live Sync: the project lies in the folder of a sync program, and another computer changed the files while the book was open here
static void folder(const QString &W)
{
    const Book b = makeBook(W);
    const QByteArray before = textsOf(b.folder);
    Desk d(b.index);
    Board *board = d.board();
    const QString map = board->addLine(QS("The stolen map")), sisters = board->addLine(QS("The two sisters")), ledger = board->addLine(QS("The ledger"));
    board->setNote(b.scenes[0], map, QS("found"));
    board->setNote(b.scenes[0], sisters, QS("a letter"));
    check(board->flush(), QS("(written)"));
    const auto read = [](const QString &file) {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    };
    const auto elsewhere = [](const QString &file, const QByteArray &bytes) {
        QFile f(file);
        check(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(), QS("(the other computer's file arrives)"));
    };
    const auto copies = [&] { return QDir(b.folder + QS("/settings/conflicts")).entryInfoList(QDir::Files); };
    const auto notes = [&](int scene) { return read(noteFile(b, scene)).value(QS("notes")).toObject(); };
    // other notes of the same scene
    QJsonObject o = read(noteFile(b, 0)), n = o.value(QS("notes")).toObject();
    n.insert(ledger, QS("the captain lies"));
    n.remove(sisters);
    o.insert(QS("notes"), n);
    elsewhere(noteFile(b, 0), QJsonDocument(o).toJson());
    board->setNote(b.scenes[0], map, QS("found by Mara"));
    check(board->flush() && notes(0).value(map).toString() == QS("found by Mara") && notes(0).value(ledger).toString() == QS("the captain lies") && !notes(0).contains(sisters),
          QS("Another computer changed the notes of the same scene: what is written has both"), QString::fromUtf8(QJsonDocument(notes(0)).toJson()));
    check(board->note(b.scenes[0], ledger) == QS("the captain lies") && copies().isEmpty(), QS("... they are in the window as well, and no copy is needed"));
    // the same note
    o = read(noteFile(b, 0));
    n = o.value(QS("notes")).toObject();
    n.insert(map, QS("found by Jonas"));
    o.insert(QS("notes"), n);
    elsewhere(noteFile(b, 0), QJsonDocument(o).toJson());
    board->setNote(b.scenes[0], map, QS("hidden again"));
    check(board->flush() && notes(0).value(map).toString().contains(QS("found by Jonas")) && notes(0).value(map).toString().contains(QS("hidden again")), QS("The same note: both texts"), notes(0).value(map).toString());
    // two names of one plot line
    const QString line = b.folder + QS("/tooldata/plot-grid/l-") + ledger + QS(".json");
    o = read(line);
    check(!o.isEmpty(), QS("(the file of a plot line)"), line);
    o.insert(QS("name"), QS("The second ledger"));
    elsewhere(line, QJsonDocument(o).toJson());
    PlotLine l = *board->line(ledger);
    l.name = QS("The captain's ledgers");
    board->setLine(l);
    check(board->flush() && read(line).value(QS("name")).toString() == QS("The captain's ledgers") && copies().size() == 1 && read(copies().value(0).filePath()).value(QS("name")).toString() == QS("The second ledger"),
          QS("Two names of one plot line: the one of this computer stands, the other file is kept"), QString::number(copies().size()));
    // a file that has not arrived whole
    elsewhere(noteFile(b, 3), "{\"notes\": {\"x");
    board->setNote(b.scenes[3], map, QS("Jonas has seen it"));
    check(board->flush() && notes(3).value(map).toString() == QS("Jonas has seen it") && copies().size() == 2, QS("A damaged file is kept before the note is written"), QString::number(copies().size()));
    check(board->flush() && copies().size() == 2, QS("... once"));
    // the sync program had two versions and put the other computer's beside ours, under a name of its own
    d.w->closeProject();
    const QString dir = b.folder + QS("/tooldata/plot-grid");
    const auto files = [&] { return QDir(dir).entryList(QDir::Files, QDir::Name); };
    const QStringList clean = files();
    o = read(noteFile(b, 3));
    o.insert(QS("notes"), QJsonObject{{sisters, QS("Mara says nothing")}});
    elsewhere(QString(noteFile(b, 3)).replace(QS(".json"), QS("-LAPTOP.json")), QJsonDocument(o).toJson());
    o = read(line);
    o.insert(QS("name"), QS("Ledgers"));
    elsewhere(QString(line).replace(QS(".json"), QS(" (Desk's conflicted copy).json")), QJsonDocument(o).toJson());
    check(d.w->openProject(b.index), QS("(opened again)"));
    board = d.board();
    check(board->note(b.scenes[3], map) == QS("Jonas has seen it") && board->note(b.scenes[3], sisters) == QS("Mara says nothing") && board->line(ledger) && board->line(ledger)->name == QS("The captain's ledgers"),
          QS("A copy that the sync program put beside a file: its notes are in the grid, and the file's own name of a plot line stands"), board->note(b.scenes[3], sisters));
    check(until([&] { return files() == clean; }, 3000) && copies().size() == 4 && notes(3).size() == 2, QS("... and the copies are in settings/conflicts, the notes in the file"), files().join(QLatin1Char(' ')));
    d.w->closeProject();
    check(d.w->openProject(b.index) && d.board()->note(b.scenes[3], sisters) == QS("Mara says nothing") && copies().size() == 4, QS("... once"));
    check(textsOf(b.folder) == before, QS("No text, no note of a document, and no binder entry changed"));
}

int main(int argc, char **argv)
{
    return storyMain(argc, argv, {{"lines", lines}, {"notes", notes}, {"look", look}, {"two", two}, {"folder", folder}, {"tablet-de", tablet}});
}
