// 0.116.0: the story timeline. The calendars (counted days, real dates, one of the story's own), the order in which the scenes happen, looks back and
// ahead, who is in two places at once, the window with mouse, pen and keyboard, the change of the calendar, two devices, and that no text changes.
//
//   xvfb-run -a ./qb_v0116t_tests /tmp/shots       (QB_STORY_PART=calendar|order|...: one part)
// Exit code = number of failed checks.
static const char *kSuite = "v0116t";
#include <QDragEnterEvent>
#include <QMimeData>
#include <QProcess>
#include <QSignalSpy>
#include "v0116_two.h"

static When on(int day, int month = 0, int year = 0, int minute = -1, const QString &part = QString())
{
    When w;
    w.set = true;
    w.day = day;
    w.month = month;
    w.year = year;
    w.minute = minute;
    w.part = part;
    return w;
}
static Calendar own()
{
    Calendar c;
    c.kind = Calendar::Own;
    c.months = {{QS("Thaw"), 40}, {QS("High Sun"), 35}, {QS("Frostmoon"), 28}};
    c.weekdays = {QS("Oneday"), QS("Twoday"), QS("Restday")};
    c.firstWeekday = 1;
    c.hours = 30;
    c.era = QS("after the Flood");
    c.leapEvery = 4;
    c.leapMonth = 3;
    return c;
}
static void setDate(Board *b, const QString &scene, const When &w, int lasts = 0, Unit unit = Unit::Hours)
{
    SceneTime t = b->time(scene);
    t.when = w;
    t.lasts = lasts;
    t.unit = unit;
    b->setTime(scene, t);
}

// ---------------------------------------------------------------- the calendars

static void calendar(const QString &)
{
    Calendar days;
    check(days.dateText(on(2)) == QS("Day 2") && days.toDay(on(3)) - days.toDay(on(1)) == 2 && days.toDay(on(-1)) == days.toDay(on(1)) - 2, QS("Counted days: \"Day 2\", and days before the first one"), days.dateText(on(2)));
    When back;
    days.fromDay(days.toDay(on(17)), &back);
    check(back.day == 17, QS("... there and back"));
    Calendar real;
    real.kind = Calendar::Real;
    check(real.toDay(on(1, 3, 1924)) - real.toDay(on(28, 2, 1924)) == 2 && real.toDay(on(1, 3, 1923)) - real.toDay(on(28, 2, 1923)) == 1 && real.daysInMonth(1900, 2) == 28 && real.daysInMonth(2000, 2) == 29, QS("Real dates know the leap years"));
    check(real.weekdayName(real.weekday(real.toDay(on(4, 3, 1923)))) == QS("Sunday") && real.dateText(on(4, 3, 1923), true).contains(QS("Sunday")) && real.dateText(on(4, 3, 1923)).contains(QS("1923")), QS("4 March 1923 was a Sunday"), real.dateText(on(4, 3, 1923), true));
    bool same = true;
    QString wrong;
    for (qint64 d = real.toDay(on(1, 1, -50)); d < real.toDay(on(1, 1, 2100)); d += 13) {
        When w;
        real.fromDay(d, &w);
        if (same && real.toDay(w) != d)
            wrong = QS("%1: %2-%3-%4").arg(d).arg(w.year).arg(w.month).arg(w.day);
        same = same && real.toDay(w) == d;
    }
    check(same, QS("Every day from the year -50 to 2100 there and back"), wrong);
    const Calendar o = own();
    check(o.daysInMonth(3, 3) == 28 && o.daysInMonth(4, 3) == 29 && o.daysInMonth(4, 1) == 40, QS("An own calendar: the leap year has one day more, in the month that was chosen"));
    check(o.toDay(on(1, 1, 5)) - o.toDay(on(1, 1, 4)) == 104 && o.toDay(on(1, 1, 4)) - o.toDay(on(1, 1, 3)) == 103, QS("... and is longer by it"));
    same = true;
    wrong.clear();
    qint64 last = o.toDay(on(1, 1, -12)) - 1;
    for (int y = -12; y < 30; ++y)
        for (int m = 1; m <= 3; ++m)
            for (int d = 1; d <= o.daysInMonth(y, m); ++d) {
                const qint64 n = o.toDay(on(d, m, y));
                When w;
                o.fromDay(n, &w);
                if (same && (n != last + 1 || w.year != y || w.month != m || w.day != d))
                    wrong = QS("%1-%2-%3: %4 (after %5) is %6-%7-%8").arg(y).arg(m).arg(d).arg(n).arg(last).arg(w.year).arg(w.month).arg(w.day);
                same = same && n == last + 1 && w.year == y && w.month == m && w.day == d;
                last = n;
            }
    check(same, QS("Every day of 42 years is one after the one before it, there and back"), wrong);
    check(o.weekdayName(o.weekday(o.toDay(on(1, 1, 1)))) == QS("Twoday") && o.weekdayName(o.weekday(o.toDay(on(3, 1, 1)))) == QS("Oneday"), QS("The weekdays begin where the writer says"));
    check(o.dateText(on(3, 3, 412), true).contains(QS("3 Frostmoon 412 after the Flood")), QS("\"3 Frostmoon 412 after the Flood\""), o.dateText(on(3, 3, 412), true));
    check(o.toDay(on(35, 3, 2)) == o.toDay(on(28, 3, 2)), QS("A day that the month does not have counts as its last one"));
    // a month gets another length: the date stays what the writer typed
    Calendar longer = o;
    longer.months[0].days = 50;
    check(longer.dateText(on(3, 3, 412)) == o.dateText(on(3, 3, 412)), QS("When a month gets another length, every date stays the date it was"));
    const Calendar r = Calendar::fromJson(o.toJson());
    check(r == o && Calendar::fromJson(real.toJson()) == real && Calendar::fromJson(QJsonObject()).kind == Calendar::Days, QS("Written and read"));
    QJsonObject broken = o.toJson();
    broken.insert(QS("months"), QJsonArray());
    broken.insert(QS("hours"), 0);
    const Calendar b = Calendar::fromJson(broken);
    When w;
    b.fromDay(b.toDay(on(1, 1, 1)) + 500, &w);
    check(b.hours >= 1 && (b.kind != Calendar::Own || b.monthCount() >= 1), QS("A broken file gives a calendar that works"));
    // times
    const struct { const char *typed; int minute; const char *part; bool ok; } times[] = {
        {"14:30", 870, "", true}, {"9", 540, "", true}, {"1430", 870, "", true}, {"930", 570, "", true}, {"9.05", 545, "", true}, {"7 h 15", 435, "", true}, {"0:00", 0, "", true},
        {"evening", -1, "evening", true}, {"Noon", -1, "noon", true}, {"", -1, "", true}, {"24:00", 0, "", false}, {"12:75", 0, "", false}, {"later", 0, "", false}};
    for (const auto &t : times) {
        When x = on(1);
        const bool ok = days.readTime(QString::fromLatin1(t.typed), &x);
        check(ok == t.ok && (!ok || (x.minute == t.minute && x.part == QLatin1String(t.part))), QS("The time \"%1\"").arg(QString::fromLatin1(t.typed)), QS("%1 %2 %3").arg(ok).arg(x.minute).arg(x.part));
    }
    When x = on(1, 1, 1);
    check(o.readTime(QS("29:30"), &x) && x.minute == 29 * 60 + 30 && !o.readTime(QS("30:00"), &x), QS("A day of 30 hours ends at 29:59"));
    check(days.gapText(1) == QS("1 day") && days.gapText(9) == QS("9 days") && days.gapText(21) == QS("3 weeks") && days.gapText(3650) == QS("10 years"), QS("Pauses in words"), days.gapText(1) + QLatin1Char('|') + days.gapText(9) + QLatin1Char('|') + days.gapText(21) + QLatin1Char('|') + days.gapText(3650));
}

// ---------------------------------------------------------------- the order of the story

static QString told(const Placed &p) { return p.told == Told::Back ? QS("<") : p.told == Told::Ahead ? QS(">") : QString(); }

static void order(const QString &W)
{
    std::unique_ptr<Project> p;
    const Book b = makeBook(W, QS("The Salt Road"), false, &p);
    if (!p)
        return;
    Board *board = Board::of(p.get());
    const auto text = [&] {
        QStringList l;
        for (const Placed &x : storyOrder(bookRows(p.get()), *board))
            l << told(x) + QString::number(x.number);
        return l.join(QLatin1Char(' '));
    };
    check(text().isEmpty(), QS("Without a date nothing is in the timeline"));
    setDate(board, b.scenes[0], on(1, 0, 0, 8 * 60));
    setDate(board, b.scenes[1], on(1, 0, 0, -1, QS("evening")));
    setDate(board, b.scenes[2], on(1, 0, 0, -1, QS("noon")));
    setDate(board, b.scenes[3], on(2));
    setDate(board, b.scenes[4], on(2, 0, 0, 9 * 60));
    setDate(board, b.scenes[5], on(3));
    setDate(board, b.scenes[10], on(-3000));
    setDate(board, b.scenes[11], on(4));
    setDate(board, b.scenes[12], on(30));
    setDate(board, b.scenes[13], on(5));
    setDate(board, b.scenes[14], on(6));
    check(text() == QS("<11 1 3 >2 4 5 6 12 14 15 >13") || text() == QS("<11 1 <3 2 4 5 6 12 14 15 >13"), QS("The scenes in the order in which they happen, with the looks back and ahead"), text());
    // a scene without a time stays behind the one before it in the book
    setDate(board, b.scenes[6], on(3, 0, 0, 20 * 60));
    setDate(board, b.scenes[7], on(3));
    check(text().contains(QS("6 7 8 12")), QS("A scene without a time stands behind the scene before it in the book, when that is on the same day"), text());
    board->undo();
    board->undo();
    check(text().contains(QS("5 6 12")), QS("(Undo takes the dates back)"), text());

    // what a question of Live Sync says about two versions of such a file: words, never the numbers of the file
    const auto json = [](const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); };
    const QString file = QS("tooldata/story-timeline/s-") + b.scenes[1];
    check(titleOfFile(p.get(), file + QS(".json")) == QS("Story Timeline: A Room Above the Inn"), QS("A question names the table and the scene"), titleOfFile(p.get(), file + QS(".json")));
    Calendar own = Calendar::ownStandard();
    own.months[0].name = QS("Frostmoon");
    board->setCalendar(own, {});
    check(board->flush(), QS("(written)"));
    QString words = wordsOfFile(b.folder, file + QS(".json"),
                                json({{QS("when"), QJsonObject{{QS("year"), 412}, {QS("month"), 1}, {QS("day"), 3}, {QS("minute"), 870}}}, {QS("lasts"), 2}, {QS("unit"), QS("h")}}));
    check(words.contains(QS("3 Frostmoon 412")) && words.contains(QS("14:30")) && words.contains(QS("2 hours")), QS("... and says the date in the calendar of the story, the time, and how long it lasts"), words);
    words = wordsOfFile(b.folder, QS("tooldata/story-timeline/calendar.json"), json(own.toJson()));
    check(words.contains(QS("Frostmoon: 30 days")) && titleOfFile(p.get(), QS("tooldata/story-timeline/calendar.json")) == QS("Story Timeline: Calendar"), QS("... and the months of two calendars"), words);
    words = wordsOfFile(b.folder, QS("tooldata/plot-grid/l-rope.json"), json({{QS("line"), QS("rope")}, {QS("name"), QS("The rope")}, {QS("color"), QS("#2a78d6")}, {QS("order"), 2}}));
    check(words == QS("The rope"), QS("... and the name of a plot line"), words);
}

// ---------------------------------------------------------------- two places at once

static void clashing(const QString &W)
{
    const Book b = makeBook(W);
    const QByteArray before = textsOf(b.folder);
    Desk d(b.index);
    Board *board = d.board();
    // scene 1 (the harbor) and scene 2 (the inn) have Mara; 4 (the harbor) has Mara and Jonas, 6 (the lighthouse) Jonas and Mara; 12 and 13 name no place, or the harbor
    setDate(board, b.scenes[0], on(1, 0, 0, 10 * 60), 2);
    setDate(board, b.scenes[1], on(1, 0, 0, 11 * 60));
    StoryWindow *s = d.open(QS("storyTime"));
    check(s && s->tab() == StoryWindow::TimeTab, QS("Project > Story Timeline opens the window"));
    if (!s)
        return;
    TimePage *g = s->time();
    TimeModel *m = g->model();
    auto *todo = g->findChild<QToolButton *>(QS("timeCheck"));
    const QString mara = b.object.value(QS("Mara Holt"));
    const auto all = [&] {
        QStringList l;
        for (const Clash &c : m->clashList())
            l << QS("%1%2").arg(d.p()->objects()->object(c.object)->name, c.fine ? QS("(fine)") : c.exact ? QS("!") : QS("?"));
        l.sort();
        return l.join(QLatin1Char(' '));
    };
    check(all().contains(QS("Mara Holt!")) && m->openClashes() >= 1 && todo->isVisible(), QS("Mara is at the harbor from 10 to 12, and at the inn at 11: shown"), all());
    setDate(board, b.scenes[1], on(1, 0, 0, 12 * 60));
    QTest::qWait(60);
    check(!all().contains(QS("Mara")) && !todo->isVisible(), QS("At 12 she can be there: nothing to check"), all());
    setDate(board, b.scenes[0], on(1, 0, 0, -1, QS("evening")));
    setDate(board, b.scenes[1], on(1, 0, 0, -1, QS("evening")));
    QTest::qWait(60);
    check(all().isEmpty(), QS("Two scenes of the same evening, one told right after the other: one way through that evening"), all());
    setDate(board, b.scenes[3], on(9));
    setDate(board, b.scenes[5], on(1, 0, 0, -1, QS("evening")));
    QTest::qWait(60);
    check(all().contains(QS("Mara Holt?")), QS("The book comes back to that evening, and she is at the lighthouse: may be right, is shown more softly"), all());
    setDate(board, b.scenes[3], When());
    setDate(board, b.scenes[5], When());
    setDate(board, b.scenes[1], on(2, 0, 0, -1, QS("evening")));
    QTest::qWait(60);
    check(all().isEmpty(), QS("On another evening: nothing"), all());
    setDate(board, b.scenes[0], on(1));
    setDate(board, b.scenes[1], on(1));
    QTest::qWait(60);
    check(all().isEmpty(), QS("Two scenes on one day without a time: nothing is said about them"), all());
    // it is right
    setDate(board, b.scenes[0], on(1, 0, 0, 10 * 60), 2);
    setDate(board, b.scenes[1], on(1, 0, 0, 11 * 60));
    QTest::qWait(60);
    const int open = m->openClashes();
    todo->click();
    QTest::qWait(60);
    check(g->scene() == b.scenes[1] || g->scene() == b.scenes[0], QS("\"1 to check\" goes to the scene"), g->titleLabel()->text());
    auto *words = g->findChild<QLabel *>(QS("timeClash0"));
    check(words && words->text().contains(QS("is also in \"")) && words->text().contains(QS("at the same time")), QS("... and says what it is"), words ? words->text() : QString());
    shot(s, QS("clash"));
    auto *right = g->findChild<QPushButton *>(QS("timeFine0"));
    check(right && right->text() == QS("This Is Right"), QS("(the button)"));
    if (right)
        QTest::mouseClick(right, Qt::LeftButton);
    QTest::qWait(60);
    check(m->openClashes() == open - 1 && all().contains(QS("(fine)")), QS("\"This Is Right\": not shown any more"), all());
    check(board->flush(), QS("(written)"));
    d.w->closeProject();
    d.w->openProject(b.index);
    s = d.open(QS("storyTime"));
    g = s->time();
    m = g->model();
    check(m->openClashes() == open - 1, QS("... also when the book is opened again"));
    g->showScene(b.scenes[1]);
    right = g->findChild<QPushButton *>(QS("timeFine0"));
    if (!right) {
        g->showScene(b.scenes[0]);
        right = g->findChild<QPushButton *>(QS("timeFine0"));
    }
    check(right && right->text() == QS("Check Again"), QS("(the button to look at it again)"));
    if (right)
        QTest::mouseClick(right, Qt::LeftButton);
    QTest::qWait(60);
    check(m->openClashes() == open, QS("\"Check Again\" takes that back"));
    d.w->closeProject();
    check(textsOf(b.folder) == before, QS("No text, no note of a document, and no binder entry changed"));
}

// ---------------------------------------------------------------- the window

static void window(const QString &W)
{
    const Book b = makeBook(W);
    const QByteArray before = textsOf(b.folder);
    Desk d(b.index);
    Board *board = d.board();
    StoryWindow *s = d.open(QS("storyTime"));
    TimePage *g = s->time();
    TimeModel *m = g->model();
    shot(s, QS("empty"));
    check(g->undated()->isVisible() && g->undated()->count() == 18, QS("At first every scene is in the list of those without a date"));
    // the first one
    auto *list = g->undated();
    QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->item(0)).center());
    auto *set = g->findChild<QPushButton *>(QS("timeSet"));
    check(g->scene() == b.scenes[0] && set->isVisible() && !g->fields()->isVisible(), QS("A click on one: \"Set a Date\""));
    QTest::mouseClick(set, Qt::LeftButton);
    QTest::qWait(40);
    check(board->time(b.scenes[0]).when == on(1) && m->order().size() == 1 && list->count() == 17 && g->fields()->isVisible(), QS("... begins with Day 1"));
    // the time
    QComboBox *time = g->fields()->timeField();
    time->lineEdit()->setFocus();
    time->lineEdit()->selectAll();
    QTest::keyClicks(time->lineEdit(), QS("8:15"));
    QTest::keyClick(time->lineEdit(), Qt::Key_Return);
    check(board->time(b.scenes[0]).when.minute == 8 * 60 + 15 && s->isVisible(), QS("A time is typed"), QString::number(board->time(b.scenes[0]).when.minute));
    time->lineEdit()->selectAll();
    QTest::keyClicks(time->lineEdit(), QS("25:99"));
    QTest::keyClick(time->lineEdit(), Qt::Key_Return);
    auto *wrong = g->findChild<QLabel *>(QS("whenWrong"));
    check(wrong->isVisible() && wrong->text().contains(QS("25:99")) && board->time(b.scenes[0]).when.minute == 8 * 60 + 15, QS("Something that is no time: said at the field, and nothing is changed"), wrong->text());
    time->lineEdit()->selectAll();
    QTest::keyClicks(time->lineEdit(), QS("Evening"));
    QTest::keyClick(time->lineEdit(), Qt::Key_Return);
    check(!wrong->isVisible() && board->time(b.scenes[0]).when.part == QS("evening") && board->time(b.scenes[0]).when.minute == -1, QS("A part of the day in place of a time"));
    // the next ones, quickly
    auto *next1 = g->findChild<QPushButton *>(QS("timeNext")), *like = g->findChild<QPushButton *>(QS("timeLike")), *later = g->findChild<QPushButton *>(QS("timeLater")), *remove = g->findChild<QPushButton *>(QS("timeRemove"));
    QTest::mouseClick(next1, Qt::LeftButton);
    check(g->scene() == b.scenes[1], QS("\"Next Scene\""));
    QTest::mouseClick(like, Qt::LeftButton);
    check(board->time(b.scenes[1]).when == board->time(b.scenes[0]).when, QS("\"Like the Scene Before\""));
    QTest::mouseClick(next1, Qt::LeftButton);
    QTest::mouseClick(later, Qt::LeftButton);
    check(board->time(b.scenes[2]).when == on(2), QS("\"One Day Later\""));
    QTest::mouseClick(remove, Qt::LeftButton);
    check(!board->time(b.scenes[2]).when.set && list->count() == 16 && g->scene() == b.scenes[2], QS("\"Remove the Date\": back in the list"));
    s->findChild<QAction *>(QS("storyUndo"))->trigger();
    QTest::qWait(40);
    check(board->time(b.scenes[2]).when == on(2), QS("... and Undo"));
    // how long it lasts
    auto *lasts = g->findChild<QSpinBox *>(QS("timeLasts"));
    auto *unit = g->findChild<QComboBox *>(QS("timeUnit"));
    g->showScene(b.scenes[2]);
    lasts->setFocus();
    lasts->selectAll();
    QTest::keyClicks(lasts, QS("3"));
    QTest::keyClick(lasts, Qt::Key_Return);
    unit->setCurrentIndex(2);
    emit unit->activated(2);
    check(board->time(b.scenes[2]).lasts == 3 && board->time(b.scenes[2]).unit == Unit::Days, QS("How long a scene lasts"));
    // a date that is being typed when another scene is chosen
    g->fields()->dayField()->setFocus();
    g->fields()->dayField()->selectAll();
    QTest::keyClicks(g->fields()->dayField(), QS("4"));
    g->showScene(b.scenes[0]);
    check(board->time(b.scenes[2]).when.day == 4 && board->time(b.scenes[0]).when.day == 1, QS("A day that is typed belongs to its scene, also when another one is chosen at once"), QS("%1 %2").arg(board->time(b.scenes[2]).when.day).arg(board->time(b.scenes[0]).when.day));
    // dragged from the list onto a scene
    const auto drag = [&](bool pen, int item, const QString &scene) {
        const QPoint from = list->visualItemRect(list->item(item)).center();
        StoryTable *t = g->table();
        const int column = m->columnOf(scene);
        t->scrollTo(m->index(0, column));
        const QPoint to = t->visualRect(m->index(0, column)).center();
#ifdef Q_OS_WIN
        // Windows drags with a loop of its own that waits for the real mouse: here the list gives what it would drag, and it is dropped
        Q_UNUSED(pen);
        check(list->dragEnabled() && (list->model()->flags(list->model()->index(item, 0)) & Qt::ItemIsDragEnabled), QS("(the scene can be dragged)"));
        const std::unique_ptr<QMimeData> carried(list->model()->mimeData({list->model()->index(item, 0)}));
        QDragEnterEvent enter(to, Qt::MoveAction | Qt::CopyAction, carried.get(), Qt::LeftButton, {});
        QApplication::sendEvent(t->viewport(), &enter);
        QDragMoveEvent over(to, Qt::MoveAction | Qt::CopyAction, carried.get(), Qt::LeftButton, {});
        QApplication::sendEvent(t->viewport(), &over);
        check(enter.isAccepted() && over.isAccepted(), QS("(the table takes it)"));
        QDropEvent drop(to, Qt::MoveAction | Qt::CopyAction, carried.get(), Qt::LeftButton, {});
        const int had = list->count();
        QApplication::sendEvent(t->viewport(), &drop);
        until([&] { return list->count() == had - 1; }); // (it leaves the list of the scenes without a date)
        QTest::qWait(60);
        return;
#endif
        QTimer::singleShot(150, qApp, [=] { // (the drag has a loop of its own)
            const QPoint there = t->viewport()->mapToGlobal(to);
            for (int i = 0; i < 3; ++i) {
                QMouseEvent move(QEvent::MouseMove, t->viewport()->mapFromGlobal(there + QPoint(i, 0)), there + QPoint(i, 0), Qt::NoButton, Qt::LeftButton, {});
                QApplication::sendEvent(t->viewport()->window()->windowHandle(), &move);
            }
            QTest::mouseMove(t->viewport()->window()->windowHandle(), t->viewport()->mapTo(t->window(), to));
            QTest::mouseRelease(t->viewport()->window()->windowHandle(), Qt::LeftButton, {}, t->viewport()->mapTo(t->window(), to));
        });
        if (pen) {
            penEvent(list->viewport(), QEvent::TabletPress, from);
            penEvent(list->viewport(), QEvent::TabletMove, from + QPoint(6, 2));
            penEvent(list->viewport(), QEvent::TabletMove, from + QPoint(30, 10));
            penEvent(list->viewport(), QEvent::TabletRelease, from + QPoint(30, 10));
        } else {
            QTest::mousePress(list->viewport(), Qt::LeftButton, {}, from);
            QMouseEvent a(QEvent::MouseMove, from + QPoint(6, 2), list->viewport()->mapToGlobal(from + QPoint(6, 2)), Qt::NoButton, Qt::LeftButton, {}), c(QEvent::MouseMove, from + QPoint(30, 10), list->viewport()->mapToGlobal(from + QPoint(30, 10)), Qt::NoButton, Qt::LeftButton, {});
            QApplication::sendEvent(list->viewport(), &a);
            QApplication::sendEvent(list->viewport(), &c);
            QTest::mouseRelease(list->viewport(), Qt::LeftButton, {}, from + QPoint(30, 10));
        }
        QTest::qWait(300);
    };
    drag(false, 0, b.scenes[2]);
    check(board->time(b.scenes[3]).when == board->time(b.scenes[2]).when && g->scene() == b.scenes[3], QS("A scene is dragged from the list onto another one: it happens at the same time"), QString::number(board->time(b.scenes[3]).when.day));
    drag(true, 0, b.scenes[0]);
    check(board->time(b.scenes[4]).when == board->time(b.scenes[0]).when, QS("... with the pen as well"), QString::number(board->time(b.scenes[4]).when.day));
    // pauses and looks back
    setDate(board, b.scenes[10], on(-3650, 0, 0, -1, QS("night")));
    setDate(board, b.scenes[11], on(20));
    QTest::qWait(60);
    int pauses = 0;
    QString said;
    for (const TimeModel::Column &c : m->columns())
        if (c.placed < 0) {
            ++pauses;
            said += c.pause + QLatin1Char('|');
        }
    check(pauses == 3 && said.contains(QS("10 years")) && said.contains(QS("3 days")) && said.contains(QS("2 weeks")), QS("The pauses stand between the scenes, in words"), said);
    g->showScene(b.scenes[10]);
    check(g->findChild<QLabel *>(QS("timeOrder"))->text().startsWith(QS("A look back")), QS("A look back is named"));
    check(m->columnOf(b.scenes[10]) == 0, QS("... and stands where it happens"));
    shot(s, QS("window"));
    // the rows
    auto *rows = g->findChild<QComboBox *>(QS("timeRows"));
    const QString line = board->addLine(QS("The stolen map"));
    board->setNote(b.scenes[10], line, QS("Lena hides it."));
    for (int r : {1, 2}) {
        rows->setCurrentIndex(r);
        emit rows->activated(r);
        QTest::qWait(40);
        const QString last = m->headerData(m->rowCount() - 1, Qt::Vertical, Qt::DisplayRole).toString();
        check(r == 1 ? last == QS("Old Mill") || last == QS("Edda's Inn") || last == QS("Lighthouse") || last == QS("Harbor") : last == QS("The stolen map"), r == 1 ? QS("The rows can be the places") : QS("... or the plot lines"), last);
    }
    g->showScene(b.scenes[10]);
    check(g->findChild<QLabel *>(QS("timeNotes"))->text().contains(QS("Lena hides it.")), QS("The plot's note of the scene is beside it"));
    rows->setCurrentIndex(0);
    emit rows->activated(0);
    d.w->closeProject();
    check(d.w->openProject(b.index) && d.board()->time(b.scenes[2]).when == on(4) && d.board()->time(b.scenes[2]).lasts == 3 && d.board()->time(b.scenes[10]).when.part == QS("night"), QS("All of it is there after the book is opened again"));
    d.w->closeProject();
    check(textsOf(b.folder) == before, QS("No text, no note of a document, and no binder entry changed"));
}

// ---------------------------------------------------------------- the calendar's dialog

static void dialog(const QString &W)
{
    const Book b = makeBook(W);
    Desk d(b.index);
    Board *board = d.board();
    setDate(board, b.scenes[0], on(1, 0, 0, 8 * 60));
    setDate(board, b.scenes[3], on(2));
    setDate(board, b.scenes[10], on(-30));
    setDate(board, b.scenes[11], on(40, 0, 0, -1, QS("noon")));
    StoryWindow *s = d.open(QS("storyTime"));
    TimePage *g = s->time();
    auto *button = g->findChild<QToolButton *>(QS("timeCalendar"));
    const auto ok = [](QWidget *w) { w->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click(); };
    // from counted days to real dates
    next(QS("storyCalendarDialog"), [&](QWidget *w) {
        auto *c = qobject_cast<CalendarDialog *>(w);
        auto *first = c->findChild<WhenFields *>(QS("calendarFirst"));
        check(c->kindButton(Calendar::Days)->isChecked() && !first->isVisible(), QS("The dialog has the calendar that is in use"));
        clickRadio(c->kindButton(Calendar::Real));
        check(first->isVisible(), QS("Another kind asks for the date of the first scene"));
        first->yearField()->setValue(1923);
        first->monthField()->setCurrentIndex(1);
        emit first->monthField()->activated(1);
        first->dayField()->setValue(20);
        c->grab().save(outDir + QS("/v0116t-real.png"));
        ok(w);
    });
    QTest::mouseClick(button, Qt::LeftButton);
    QTest::qWait(60);
    check(board->calendar().kind == Calendar::Real && board->time(b.scenes[10]).when == on(20, 2, 1923) && board->time(b.scenes[0]).when == on(23, 3, 1923, 8 * 60) && board->time(b.scenes[3]).when == on(24, 3, 1923) && board->time(b.scenes[11]).when.part == QS("noon"),
          QS("The other scenes keep their distance, and their times"), board->calendar().dateText(board->time(b.scenes[0]).when));
    check(g->model()->dayText(0).contains(QS("1923")), QS("... and the timeline shows the dates"), g->model()->dayText(0));
    // one step back is all of it
    s->findChild<QAction *>(QS("storyUndo"))->trigger();
    QTest::qWait(40);
    check(board->calendar().kind == Calendar::Days && board->time(b.scenes[0]).when == on(1, 0, 0, 8 * 60) && board->time(b.scenes[10]).when == on(-30), QS("One Undo takes the calendar and every date back"));
    // one of the story's own
    next(QS("storyCalendarDialog"), [&](QWidget *w) {
        auto *c = qobject_cast<CalendarDialog *>(w);
        clickRadio(c->kindButton(Calendar::Own));
        auto *months = c->findChild<QTableWidget *>(QS("calendarMonths"));
        check(months->isVisible() && months->rowCount() == 12, QS("An own calendar begins with twelve months"));
        for (int i = 0; i < 9; ++i) {
            months->setCurrentCell(months->rowCount() - 1, 0);
            c->findChild<QPushButton *>(QS("calendarRemoveMonth"))->click();
        }
        check(months->rowCount() == 3, QS("... some can go"));
        const char *names[] = {"High Sun", "Thaw", "Frostmoon"};
        const int days[] = {35, 40, 28};
        for (int i = 0; i < 3; ++i) {
            months->item(i, 0)->setText(QLatin1String(names[i]));
            months->item(i, 1)->setData(Qt::EditRole, days[i]);
        }
        months->setCurrentCell(1, 0);
        c->findChild<QPushButton *>(QS("calendarUp"))->click();
        check(months->item(0, 0)->text() == QS("Thaw") && months->item(1, 0)->text() == QS("High Sun") && months->item(0, 1)->data(Qt::EditRole).toInt() == 40, QS("... and change places"));
        check(c->findChild<QLabel *>(QS("calendarYearLength"))->text().contains(QS("103")), QS("The length of the year is said"), c->findChild<QLabel *>(QS("calendarYearLength"))->text());
        QTest::keyClicks(c->findChild<QLineEdit *>(QS("calendarWeekdays")), QS("Oneday, Twoday, Restday"));
        c->findChild<QComboBox *>(QS("calendarFirstWeekday"))->setCurrentIndex(1);
        c->findChild<QSpinBox *>(QS("calendarHours"))->setValue(30);
        QTest::keyClicks(c->findChild<QLineEdit *>(QS("calendarEra")), QS("after the Flood"));
        c->findChild<QSpinBox *>(QS("calendarLeap"))->setValue(4);
        c->findChild<QComboBox *>(QS("calendarLeapMonth"))->setCurrentIndex(2);
        auto *first = c->findChild<WhenFields *>(QS("calendarFirst"));
        first->yearField()->setValue(412);
        first->monthField()->setCurrentIndex(2);
        emit first->monthField()->activated(2);
        first->dayField()->setValue(28);
        c->grab().save(outDir + QS("/v0116t-own.png"));
        check(c->calendar() == own(), QS("(the calendar is the one that was typed)"));
        // Enter in a field does not close the window by surprise
        QTest::keyClick(c->findChild<QLineEdit *>(QS("calendarEra")), Qt::Key_Return);
        check(c->isVisible(), QS("Enter in a field does not close the dialog"));
        ok(w);
    });
    QTest::mouseClick(button, Qt::LeftButton);
    QTest::qWait(60);
    const Calendar mine = board->calendar();
    check(mine == own() && board->time(b.scenes[10]).when == on(28, 3, 412) && mine.toDay(board->time(b.scenes[0]).when) - mine.toDay(board->time(b.scenes[10]).when) == 31, QS("The story's own calendar, with every distance kept"), mine.dateText(board->time(b.scenes[0]).when, true));
    shot(s, QS("own-calendar"));
    g->showScene(b.scenes[0]);
    check(g->findChild<QLabel *>(QS("whenWeekday"))->isVisible(), QS("... and its weekday is beside the date"));
    // changing a month's length keeps the dates as they were typed
    const When before = board->time(b.scenes[0]).when;
    next(QS("storyCalendarDialog"), [&](QWidget *w) {
        auto *c = qobject_cast<CalendarDialog *>(w);
        c->findChild<QTableWidget *>(QS("calendarMonths"))->item(0, 1)->setData(Qt::EditRole, 44);
        ok(w);
    });
    QTest::mouseClick(button, Qt::LeftButton);
    QTest::qWait(60);
    check(board->calendar().months.first().days == 44 && board->time(b.scenes[0]).when == before, QS("A month gets another length: the dates stay what they were"));
    next(QS("storyCalendarDialog"), [&](QWidget *w) { qobject_cast<QDialog *>(w)->reject(); });
    QTest::mouseClick(button, Qt::LeftButton);
    check(board->calendar().months.first().days == 44, QS("Cancel changes nothing"));
    board->flush();
    d.w->closeProject();
    check(d.w->openProject(b.index) && d.board()->calendar().months.size() == 3 && d.board()->calendar().era == QS("after the Flood") && d.board()->time(b.scenes[0]).when == before, QS("... and it is there after the book is opened again"));
    d.w->closeProject();
}

// ---------------------------------------------------------------- two devices

static void two(const QString &W)
{
    const Book b = makeBook(W);
    Two t(W, b);
    if (!t.ok)
        return;
    t.open(t.a, QS("storyTime"));
    StoryWindow *sb = t.open(t.b, QS("storyTime"));
    Board *a = t.a.board(), *c = t.b.board();
    setDate(a, b.scenes[0], on(3, 0, 0, 600));
    check(until([&] { return sb->time()->model()->columnOf(b.scenes[0]) >= 0 && c->time(b.scenes[0]).when == on(3, 0, 0, 600); }, 15000), QS("A date of one device is in the timeline of the other"));
    setDate(a, b.scenes[1], on(4));
    setDate(c, b.scenes[2], on(5));
    check(until([&] { return a->timedScenes().size() == 3 && c->timedScenes().size() == 3; }, 15000), QS("Two scenes at the same moment: both have both"));
    // the same scene at the same moment: one of the dates stands, the same one on both
    setDate(a, b.scenes[3], on(6));
    setDate(c, b.scenes[3], on(7));
    QTest::qWait(1500);
    check(until([&] { return a->time(b.scenes[3]).when == c->time(b.scenes[3]).when && a->time(b.scenes[3]).when.set; }, 15000), QS("The same scene at the same moment: one date stands, the same one on both"), QS("%1 %2").arg(a->time(b.scenes[3]).when.day).arg(c->time(b.scenes[3]).when.day));
    // the calendar
    QHash<QString, When> dates;
    for (const QString &s : a->timedScenes())
        dates.insert(s, on(a->time(s).when.day, 1, 412, a->time(s).when.minute));
    a->setCalendar(own(), dates);
    check(until([&] { return c->calendar() == own() && c->time(b.scenes[1]).when == on(4, 1, 412); }, 15000), QS("The calendar and the dates in it arrive together"));
}

// ---------------------------------------------------------------- German, on a tablet held upright

static void tablet(const QString &W)
{
    windowcare::setTabletMode(true);
    const Book b = makeBook(W);
    Desk d(b.index, QSize(784, 1180));
    Board *board = d.board();
    setDate(board, b.scenes[0], on(1, 0, 0, 8 * 60));
    setDate(board, b.scenes[1], on(1, 0, 0, -1, QS("evening")));
    setDate(board, b.scenes[3], on(2, 0, 0, 10 * 60), 2);
    setDate(board, b.scenes[5], on(2, 0, 0, 11 * 60), 1);
    setDate(board, b.scenes[10], on(-3650, 0, 0, -1, QS("night")));
    setDate(board, b.scenes[11], on(9));
    StoryWindow *s = d.open(QS("storyTime"));
    s->resize(784, 1180);
    QTest::qWait(80);
    s->time()->showScene(b.scenes[5]);
    shot(s, QS("tablet-de"));
    check(s->minimumSizeHint().width() <= 750, QS("The window fits a tablet held upright"), QString::number(s->minimumSizeHint().width()));
    QStringList small;
    for (QAbstractButton *x : s->time()->findChildren<QAbstractButton *>())
        if (x->isVisible() && !x->objectName().isEmpty() && !x->objectName().startsWith(QS("qt_")) && (x->height() < 30 || x->width() < 30))
            small << QS("%1 %2x%3").arg(x->objectName()).arg(x->width()).arg(x->height());
    check(small.isEmpty(), QS("What is tapped is wide enough for a finger"), small.join(QS(", ")));
    next(QS("storyCalendarDialog"), [&](QWidget *w) {
        auto *c = qobject_cast<CalendarDialog *>(w);
        clickRadio(c->kindButton(Calendar::Own));
        QTest::qWait(40);
        c->grab().save(outDir + QS("/v0116t-calendar-de.png"));
        check(c->minimumSizeHint().width() <= 750, QS("The dialog of the calendar fits, too"), QString::number(c->minimumSizeHint().width()));
        c->reject();
    });
    QTest::mouseClick(s->time()->findChild<QToolButton *>(QS("timeCalendar")), Qt::LeftButton);
    d.w->closeProject();
}

int main(int argc, char **argv)
{
    return storyMain(argc, argv, {{"calendar", calendar}, {"order", order}, {"clashing", clashing}, {"window", window}, {"dialog", dialog}, {"two", two}, {"tablet-de", tablet}});
}
