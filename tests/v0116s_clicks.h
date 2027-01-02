// The windows of the series as a writer uses them: with the mouse, the keys, and a finger (the part "clicks"), and how they fit on a
// tablet (the part "tablet").
#include <QComboBox>
#include <QPointingDevice>
#include <QScrollArea>
#include <QSpinBox>

static QPointingDevice *finger()
{
    static QPointingDevice *d = QTest::createTouchDevice();
    return d;
}
// the writer scrolls to it
static void reveal(QWidget *w)
{
    for (QWidget *p = w->parentWidget(); p; p = p->parentWidget())
        if (auto *a = qobject_cast<QScrollArea *>(p)) {
            a->ensureWidgetVisible(w);
            QTest::qWait(20);
        }
}
static void tap(QWidget *w, const QPoint &at = QPoint())
{
    reveal(w);
    const QPoint p = at.isNull() ? w->rect().center() : at;
    // (the window gets the touch, as from the system: on a tablet, where every window fills the screen, Qt's test would look for the one in front)
    QWindow *win = w->window()->windowHandle();
    const QPoint there = w->mapTo(w->window(), p);
    QTest::touchEvent(win, finger()).press(0, there, win);
    QTest::qWait(30);
    QTest::touchEvent(win, finger()).release(0, there, win);
    QTest::qWait(30);
}
// a menu that stands open: its line is clicked where it stands
static bool pick(QMenu *m, const QString &text)
{
    for (QAction *a : m->actions())
        if (a->text().remove(QLatin1Char('&')) == text) {
            if (!a->isEnabled())
                return false;
            QTest::mouseClick(m, Qt::LeftButton, {}, m->actionGeometry(a).center());
            QTest::qWait(20);
            return true;
        }
    return false;
}
// the button's menu, opened with the mouse or a finger, and a line in it. The menu has an event loop of its own: the click comes from a timer.
static bool pickFrom(QToolButton *b, const QString &text, bool byFinger = false)
{
    bool ok = false, done = false;
    if (!b || !b->isVisible())
        return false;
    QStringList lines;
    // (2027-01-02: it looks until the menu is there. A finger's button opens it only when the finger is up, and a slow tablet takes longer than the 150 ms
    // that this waited; the menu that came after them stood open over all that followed)
    QTimer look;
    int seen = 0, looks = 0;
    QObject::connect(&look, &QTimer::timeout, b, [&] {
        QMenu *m = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!m) {
            seen = 0;
            if (++looks > 160) {
                look.stop();
                done = true;
            }
            return;
        }
        if (++seen < 4)
            return;
        look.stop();
        for (QAction *a : m->actions())
            lines << a->text();
        ok = pick(m, text);
        if (!ok)
            m->close();
        done = true;
    });
    look.start(30);
    reveal(b);
    if (byFinger)
        tap(b);
    else
        QTest::mouseClick(b, Qt::LeftButton);
    until([&] { return done; }, 8000);
    look.stop();
    QTest::qWait(200);
    if (!ok)
        std::printf("      the menu had: %s\n", qPrintable(lines.join(QS(" | "))));
    return ok;
}
// what is to be done in the next window that comes up (it holds the program until it is closed)
static void inNext(const std::function<void(QDialog *)> &what, int tries = 40)
{
    QTimer::singleShot(80, qApp, [what, tries] {
        if (auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
            what(d);
        else if (tries > 0)
            inNext(what, tries - 1);
        else
            check(false, QS("(a window came up)"));
    });
}
template<class T> static T *named(QWidget *in, const QString &name) { return in->findChild<T *>(name); }
static QPushButton *button(QWidget *in, const QString &name) { return named<QPushButton>(in, name); }
static bool press(QWidget *in, const QString &name)
{
    QPushButton *b = button(in, name);
    if (!b || !b->isVisible() || !b->isEnabled())
        return false;
    QTest::mouseClick(b, Qt::LeftButton);
    QTest::qWait(20);
    return true;
}
static QTreeWidgetItem *lineOf(QTreeWidget *t, const QString &words)
{
    for (QTreeWidgetItemIterator it(t); *it; ++it)
        for (int c = 0; c < t->columnCount(); ++c)
            if ((*it)->text(c).contains(words))
                return *it;
    return nullptr;
}
static bool choose(QTreeWidget *t, const QString &words)
{
    QTreeWidgetItem *i = lineOf(t, words);
    if (!i)
        return false;
    t->scrollToItem(i);
    QTest::mouseClick(t->viewport(), Qt::LeftButton, {}, t->visualItemRect(i).center());
    return t->currentItem() == i;
}

static QStringList idsOf(const Book &b)
{
    QStringList l;
    for (const Object *o : b.p->objects()->objects())
        l << o->id;
    return l;
}

static void clicks(const QString &W)
{
    std::printf("== the sheet, with mouse and finger\n");
    Book a(make(W + QS("/one"), QS("The Drowned Bell"))), b(make(W + QS("/two"), QS("Ash and Lantern")));
    fill(a, W);
    a.w()->start(QS("The Salt Roads"), QS("The Drowned Bell"), 1, idsOf(a));
    a.save();
    b.w()->join(series::readBook(a.folder()), QS("Ash and Lantern"), 2, {}, {}, b.w()->planJoin(series::readBook(a.folder())).fresh);
    b.save();
    b.x->begin(0);
    b.settle();
    const QString ia = a.index;
    a.close();
    const QString mara = QS("Mara Venn");

    Window w;
    w.openProject(ia);
    Project *p = w.project();
    series::World *world = p->objects()->world();
    series::Exchange *x = seriesui::exchangeOf(p);
    const auto compare = [&] {
        QString err;
        p->save(&err);
        b.compare();
        b.save();
        x->compareNow();
        QTest::qWait(10);
        until([&] { return !x->busy(); });
        QTest::qWait(10);
    };
    const auto idHere = [&](const QString &name) {
        for (const Object *o : p->objects()->objects())
            if (o->name == name)
                return o->id;
        return QString();
    };
    const auto here = [&](const QString &name, const QString &field) {
        const Object *o = p->objects()->object(idHere(name));
        return o ? o->text(field) : QS("<not there>");
    };
    ObjectsWindow *ow = ObjectsWindow::open(p, QString(), &w);
    ow->resize(1100, 860);
    ow->panel()->showObject(idHere(mara));
    QTest::qWait(80);
    ObjectForm *form = ow->panel()->form();
    SeriesMark *hair = form->seriesMark(QS("f:hair"));
    check(hair && hair->isVisible() && hair->state() == series::FieldState::Shared, QS("Beside a field stands the mark of the series"));
    if (!hair)
        return;
    check(pickFrom(hair, QS("Change It Only in This Book")) && hair->state() == series::FieldState::Own, QS("Its menu makes the field one of this book alone"));
    QLineEdit *hairField = named<QLineEdit>(form, QS("field:hair"));
    check(hairField, QS("(the field is there)"));
    if (!hairField)
        return;
    QTest::mouseClick(hairField, Qt::LeftButton);
    hairField->selectAll();
    QTest::keyClicks(hairField, QS("shaved"));
    compare();
    check(here(mara, QS("hair")) == QS("shaved") && b.text(mara, QS("hair")) == QS("black, tied back"), QS("What is typed there stays in this book"), b.text(mara, QS("hair")));
    check(pickFrom(hair, QS("Use the Value of the Series"), true) && here(mara, QS("hair")) == QS("black, tied back"), QS("With a finger: the value of the series is back"), here(mara, QS("hair")));
    check(hairField->text() == QS("black, tied back"), QS("... and the field shows it"), hairField->text());
    pickFrom(hair, QS("Change It Only in This Book"));
    hairField->selectAll();
    QTest::keyClicks(hairField, QS("cut short"));
    check(pickFrom(hair, QS("Use This Value in All Books"), true), QS("With a finger: a value of this book for all books"));
    compare();
    check(b.text(mara, QS("hair")) == QS("cut short") && hair->state() == series::FieldState::Shared, QS("... and the other book has it"), b.text(mara, QS("hair")));
    bool took = false;
    inNext([&](QDialog *d) {
        auto *l = named<QTreeWidget>(d, QS("seriesVersionList"));
        took = l && choose(l, QS("black, tied back")) && press(d, QS("seriesUse"));
        if (!took)
            d->reject();
    });
    check(pickFrom(hair, QS("Earlier Values...")) && took && here(mara, QS("hair")) == QS("black, tied back"), QS("An earlier value is taken back from the list"), here(mara, QS("hair")));
    compare();
    check(b.text(mara, QS("hair")) == QS("black, tied back"), QS("... in every book"));

    std::printf("== two versions\n");
    b.set(mara, QS("background"), QS("Born in the lamp room."));
    b.set(mara, QS("eyes"), QS("green"));
    b.save();
    {
        Object o = *p->objects()->object(idHere(mara));
        o.values.insert(QS("background"), QS("Learned to dive before she could read."));
        o.values.insert(QS("eyes"), QS("brown"));
        p->objects()->update(o);
    }
    compare();
    SeriesMark *back = form->seriesMark(QS("f:background")), *eyes = form->seriesMark(QS("f:eyes"));
    check(back->state() == series::FieldState::Two && eyes->state() == series::FieldState::Two && form->seriesBox()->isVisible(), QS("Both fields say that there are two versions"));
    check(here(mara, QS("background")) == QS("Learned to dive before she could read."), QS("... and this book goes on with what was written in it"));
    bool both = false;
    inNext([&](QDialog *d) {
        both = press(d, QS("seriesBoth"));
        if (!both)
            d->reject();
    });
    check(pickFrom(back, QS("Choose Between Two Versions..."), true) && both && here(mara, QS("background")).contains(QS("Learned to dive")) && here(mara, QS("background")).contains(QS("Born in the lamp")),
          QS("With a finger: both texts are kept in the field"), here(mara, QS("background")));
    QPushButton *note = button(form, QS("seriesNoteButton"));
    bool used = false;
    inNext([&](QDialog *d) {
        auto *l = named<QTreeWidget>(d, QS("seriesVersionList"));
        used = l && choose(l, QS("green")) && press(d, QS("seriesUse"));
        if (!used)
            d->reject();
    });
    check(note && note->isVisible(), QS("The box at the top says it, too"));
    if (note) {
        reveal(note);
        QTest::mouseClick(note, Qt::LeftButton);
    }
    QTest::qWait(300);
    check(used && here(mara, QS("eyes")) == QS("green") && world->withTwoVersions().isEmpty(), QS("... and its button leads to the choice"), here(mara, QS("eyes")));
    compare();
    check(b.text(mara, QS("eyes")) == QS("green") && b.text(mara, QS("background")) == here(mara, QS("background")) && b.w()->withTwoVersions().isEmpty(), QS("The choice counts in the other book"));

    std::printf("== what this book adds\n");
    QPlainTextEdit *state = form->seriesBox()->stateField();
    QTest::mouseClick(state->viewport(), Qt::LeftButton);
    QTest::keyClicks(state, QS("Lost her left arm."));
    // (which field of the window has the keys; whether the window itself is the active one is Android's affair in this suite, which runs without the
    // program's care for the windows)
    const bool had = ow->focusWidget() == state;
    compare();
    const QString adds = b.w()->stateText(b.find(mara), world->book());
    check(adds == QS("Lost her left arm."), QS("What is typed in the state of this book shows in the other one"), adds);
    const QWidget *has = ow->focusWidget();
    check(had && has == state && state->toPlainText() == QS("Lost her left arm."), QS("... and writing in it is not disturbed by the comparing"),
          QS("before: %1; now: %2 %3, \"%4\"").arg(had).arg(has ? QLatin1String(has->metaObject()->className()) : QLatin1String("none"), has ? has->objectName() : QString(), state->toPlainText()));

    std::printf("== out of the series, and back\n");
    QStringList asked;
    int answer = 0;
    seriesui::hooks().ask = [&](const QString &, const QString &text, const QStringList &buttons) {
        asked << text + QS(" [") + buttons.join(QS(", ")) + QS("]");
        return answer;
    };
    const QString tobin = QS("Tobin Ashe");
    ow->panel()->showObject(idHere(tobin));
    QTest::qWait(50);
    form = ow->panel()->form();
    check(pickFrom(form->seriesBox()->menuButton(), QS("Take It Out of the Series...")) && asked.size() == 1, QS("Taking a sheet out is asked once"), asked.join(QS("\n")));
    compare();
    b.set(tobin, QS("age"), QS("40"));
    b.save();
    compare();
    check(here(tobin, QS("age")).isEmpty() && b.text(tobin, QS("role")) == QS("Supporting"), QS("Each book keeps the sheet, and they no longer share it"));
    check(pickFrom(form->seriesBox()->menuButton(), QS("Share It With the Series"), true), QS("With a finger: it is shared again"));
    compare();
    compare();
    check(b.st()->objects().size() == p->objects()->objects().size(), QS("... and no book has it twice"), QS("%1 and %2").arg(b.st()->objects().size()).arg(p->objects()->objects().size()));

    std::printf("== deleting\n");
    asked.clear();
    answer = 0;
    ow->panel()->deleteObject(idHere(QS("Ash Harbor")));
    compare();
    check(asked.size() == 1 && asked.first().contains(QS("Delete in This Book Only")) && idHere(QS("Ash Harbor")).isEmpty() && !b.find(QS("Ash Harbor")).isEmpty(), QS("Delete in This Book Only: the other book keeps the sheet"), asked.join(QS("\n")));
    ow->panel()->showObject(idHere(mara));
    QTest::qWait(50);
    form = ow->panel()->form();
    QWidget *chip = nullptr;
    for (QAbstractButton *c : form->findChildren<QAbstractButton *>())
        if (c->isVisible() && c->text().contains(QS("(not in this book)")))
            chip = c;
    check(chip, QS("A link to it says that it is not in this book"));
    asked.clear();
    if (chip)
        tap(chip);
    until([&] { return !idHere(QS("Ash Harbor")).isEmpty(); }, 2000);
    check(asked.size() == 1 && !idHere(QS("Ash Harbor")).isEmpty() && here(QS("Ash Harbor"), QS("rule")) == QS("the Harbor Council"), QS("... a tap on it brings the whole sheet back, after a question"), asked.join(QS("\n")));
    compare();
    asked.clear();
    answer = 1;
    ow->panel()->deleteObject(idHere(QS("Saltmere")));
    compare();
    check(idHere(QS("Saltmere")).isEmpty() && !b.find(QS("Saltmere")).isEmpty() && b.w()->deletedElsewhere().size() == 1, QS("Delete in All Books: the other book still has it, and asks"));
    // ... and from the other side
    {
        const QString bell = b.find(QS("The Drowned Bell"));
        b.w()->takeOut(bell, true);
        b.st()->remove(bell);
    }
    b.save();
    compare();
    ow->panel()->showObject(idHere(QS("The Drowned Bell")));
    QTest::qWait(50);
    form = ow->panel()->form();
    QPushButton *second = button(form, QS("seriesNoteSecond")), *first = button(form, QS("seriesNoteButton"));
    check(first && first->isVisible() && second && second->isVisible(), QS("A sheet that another book deleted for all is still here, with two buttons"));
    QPushButton *keep = first && first->text().startsWith(QS("Keep")) ? first : second;
    if (keep)
        tap(keep);
    QTest::qWait(100);
    check(!idHere(QS("The Drowned Bell")).isEmpty() && world->deletedElsewhere().isEmpty(), QS("Keep It keeps it"));
    ow->close();
    QTest::qWait(20);

    std::printf("== the window of the series\n");
    answer = 0;
    asked.clear();
    SeriesDialog d(p, &w);
    d.show();
    QTest::qWait(80);
    QTreeWidget *books = d.bookList();
    check(books->topLevelItemCount() == 2 && lineOf(books, QS("Ash and Lantern")), QS("It lists the two books"));
    choose(books, QS("Ash and Lantern"));
    check(press(&d, QS("seriesUp")) && books->topLevelItem(0)->text(1) == QS("Ash and Lantern"), QS("Up moves a book in the series"), books->topLevelItem(0)->text(1));
    choose(books, QS("Ash and Lantern"));
    check(press(&d, QS("seriesDown")) && books->topLevelItem(1)->text(1) == QS("Ash and Lantern"), QS("... and Down back"));
    choose(books, QS("Ash and Lantern"));
    press(&d, QS("seriesEdit"));
    if (auto *e = books->viewport()->findChild<QLineEdit *>()) {
        e->selectAll();
        QTest::keyClicks(e, QS("Ash and Lanterns"));
        QTest::keyClick(e, Qt::Key_Return);
        QTest::qWait(30);
    }
    compare();
    check(d.isVisible() && lineOf(books, QS("Ash and Lanterns")), QS("Rename changes the title in the list, and Enter does not close the window"));
    QString inB;
    for (const series::Book &k : b.w()->books())
        inB += k.title + QS("/");
    check(inB.contains(QS("Ash and Lanterns/")), QS("... and the other book knows it"), inB);
    b.st()->create(kChars, QString(), QS("Captain Roe"));
    b.w()->setNewOnesShared(false);
    const QString loner = b.st()->create(kChars, QString(), QS("Old Wick"));
    b.save();
    compare();
    check(!idHere(QS("Captain Roe")).isEmpty() && idHere(QS("Old Wick")).isEmpty() && !loner.isEmpty(), QS("A new character of the other book is here; one that it keeps for itself is not"));
    asked.clear();
    answer = 0;
    p->objects()->remove(idHere(QS("Captain Roe")));
    d.refresh();
    check(choose(d.sheetList(), QS("Captain Roe")) && press(&d, QS("seriesAct")) && !idHere(QS("Captain Roe")).isEmpty(), QS("A sheet that only the series has is brought in from the list"));
    check(press(&d, QS("seriesCompare")), QS("Compare Now can be pressed"));
    until([&] { return !x->busy(); });
    check(press(&d, QS("seriesLeave")) && world->state() == series::World::State::Left && !idHere(mara).isEmpty(), QS("Leave: the book keeps its sheets"), asked.join(QS("\n")));
    check(press(&d, QS("seriesBack")) && world->active(), QS("... and Come Back takes it in again"));
    compare();
    compare();
    check(b.st()->objects().size() == p->objects()->objects().size() + 1, QS("... with no sheet twice"), QS("%1 and %2").arg(b.st()->objects().size()).arg(p->objects()->objects().size()));
    d.close();

    std::printf("== a third book joins by hand\n");
    Book c(make(W + QS("/three"), QS("The Last Lantern")));
    c.st()->create(kChars, QString(), QS("mara venn"));
    c.save();
    const QString ic = c.index, folderB = b.folder();
    c.close();
    {
        Window w3;
        w3.openProject(ic);
        SeriesDialog j(w3.project(), &w3);
        j.show();
        QTest::qWait(50);
        check(!qobject_cast<QLineEdit *>(j.focusWidget()), QS("No text field has the focus at the start (a tablet would show its keyboard)"));
        seriesui::hooks().folder = [&](const QString &) { return folderB; };
        seriesui::hooks().ask = {};
        bool joined = false;
        inNext([&](QDialog *jd) {
            auto *l = named<QTreeWidget>(jd, QS("seriesJoinList"));
            joined = l && lineOf(l, QS("Mara Venn")) && press(jd, QS("seriesJoinGo"));
            if (!joined)
                jd->reject();
        });
        check(press(&j, QS("seriesJoinOther")) && joined, QS("Join from a chosen folder, with the list of what happens"));
        QTest::qWait(100);
        int maras = 0;
        for (const Object *o : w3.project()->objects()->objects())
            maras += o->name.compare(mara, Qt::CaseInsensitive) == 0;
        check(w3.project()->objects()->world()->active() && maras == 1 && w3.project()->objects()->objects().size() > 4, QS("The same character of both is one sheet, and the others are there"), QS("%1, %2 sheets").arg(maras).arg(w3.project()->objects()->objects().size()));
        w3.project()->save();
    }
    seriesui::hooks() = {};
}

static void tablet(const QString &W)
{
    std::printf("== on a tablet\n");
    Book a(make(W + QS("/one"), QS("The Drowned Bell"))), b(make(W + QS("/two"), QS("Ash and Lantern"))), c(make(W + QS("/three"), QS("The Last Lantern")));
    fill(a, W);
    a.w()->start(QS("The Salt Roads"), QS("The Drowned Bell"), 1, idsOf(a));
    a.save();
    b.w()->join(series::readBook(a.folder()), QS("Ash and Lantern"), 2, {}, {}, b.w()->planJoin(series::readBook(a.folder())).fresh);
    b.set(QS("Mara Venn"), QS("hair"), QS("white"));
    b.w()->setStateText(b.find(QS("Mara Venn")), QS("Lost her left arm at the lantern gate."));
    b.save();
    b.x->begin(0);
    b.settle();
    a.set(QS("Mara Venn"), QS("hair"), QS("gray"));
    a.save();
    const QString ia = a.index, ic = c.index, fb = b.folder();
    a.close();
    c.close();
    QTranslator german;
    check(german.load(QS(":/translations/quillbinder_de.qm")), QS("(the German texts are there)"));
    for (const bool de : {false, true}) {
        const QString lang = de ? QS("de") : QS("en");
        if (de)
            QCoreApplication::installTranslator(&german);
        const auto look = [&](QDialog *d, const QString &name) {
            d->show();
            QTest::qWait(60);
            const int least = d->minimumSizeHint().width();
            check(least <= 750, QS("%1 (%2) fits into 750 units").arg(name, lang), QString::number(least));
            d->resize(qMin(784, qMax(least, 760)), qMin(1180, d->height()));
            QTest::qWait(40);
            QStringList small, nameless;
            for (QWidget *x : d->findChildren<QWidget *>()) {
                if (!x->isVisible() || x->objectName() == QLatin1String("qt_spinbox_lineedit") || !(qobject_cast<QAbstractButton *>(x) || qobject_cast<QLineEdit *>(x) || qobject_cast<QAbstractSpinBox *>(x) || qobject_cast<QComboBox *>(x) || qobject_cast<QTreeWidget *>(x)))
                    continue;
                if (x->objectName().isEmpty())
                    nameless << QLatin1String(x->metaObject()->className()) + QS(" ") + (qobject_cast<QAbstractButton *>(x) ? qobject_cast<QAbstractButton *>(x)->text() : QString());
#ifdef Q_OS_WIN
                const int lowest = 16; // (Windows' own text is smaller than a tablet's: a check box is 16 to 17 high, a button 19 to 23)
#else
                const int lowest = 20;
#endif
                if (x->width() < 30 || x->height() < lowest)
                    small << x->objectName() + QS(" %1 x %2").arg(x->width()).arg(x->height());
            }
            check(nameless.isEmpty(), QS("... everything in it has a name for the tests of a tablet"), nameless.join(QS(", ")));
            check(small.isEmpty(), QS("... and can be hit"), small.join(QS(", ")));
            bool byEnter = false;
            for (QPushButton *b : d->findChildren<QPushButton *>())
                byEnter = byEnter || b->isDefault();
            check(!byEnter, QS("... Enter in a field presses no button"));
            check(!qobject_cast<QLineEdit *>(d->focusWidget()), QS("... and no keyboard comes up by itself"), d->focusWidget() ? d->focusWidget()->objectName() : QString());
            shot(d, QS("t-%1-%2").arg(name, lang));
            d->close();
        };
        {
            Window w;
            w.openProject(ia);
            auto *x = seriesui::exchangeOf(w.project());
            x->compareNow();
            until([&] { return !x->busy(); });
            QString mara;
            for (const Object *o : w.project()->objects()->objects())
                if (o->name == QS("Mara Venn"))
                    mara = o->id;
            SeriesDialog d(w.project(), &w);
            look(&d, QS("series"));
            SeriesVersionsDialog v(w.project(), mara, QS("f:hair"), &w);
            look(&v, QS("versions"));
            ObjectsWindow *ow = ObjectsWindow::open(w.project(), QString(), &w);
            ow->resize(784, 1180);
            ow->panel()->showObject(mara);
            QTest::qWait(80);
            shot(ow, QS("t-sheet-%1").arg(lang));
            QStringList small;
            for (SeriesMark *m : ow->panel()->form()->findChildren<SeriesMark *>())
                if (m->isVisible() && (m->width() < 30 || m->height() < 28))
                    small << m->key();
            check(small.isEmpty() && ow->panel()->form()->findChildren<SeriesMark *>().size() > 5, QS("The marks of a sheet can be hit with a finger"), small.join(QS(", ")));
            ow->close();
            QTest::qWait(20);
        }
        {
            Window w;
            w.openProject(ic);
            SeriesDialog d(w.project(), &w);
            look(&d, QS("start"));
            SeriesJoinDialog j(w.project(), series::readBook(fb), &w);
            look(&j, QS("join"));
        }
        if (de)
            QCoreApplication::removeTranslator(&german);
    }
}
