// (a part of v0116s_tests.cpp: encrypted books, and the windows)

static void locked(const QString &)
{
}

// ---------------------------------------------------------------- the windows, with an invented series

struct Window : MainWindow {
    Window()
    {
        resize(1280, 800);
        show();
        QTest::qWait(50);
    }
    ~Window() override { closeProject(); }
};

static void fill(Book &a, const QString &W)
{
    const auto put = [&](const QString &cat, const QString &name, const QVariantMap &v) {
        const QString id = a.st()->create(cat, QString(), name);
        Object o = *a.st()->object(id);
        o.values = v;
        a.st()->update(o);
        return id;
    };
    const QString harbor = put(kLocs, QS("Ash Harbor"), {{QS("kind"), QS("Town")}, {QS("rule"), QS("the Harbor Council")}, {QS("description"), QS("Gray roofs, black water, and a bell that rings under it.")}});
    const QString salt = put(kLocs, QS("Saltmere"), {{QS("kind"), QS("Village")}});
    const QString tobin = put(kChars, QS("Tobin Ashe"), {{QS("role"), QS("Supporting")}, {QS("livesIn"), QStringList{harbor}}});
    const QString ilse = put(kChars, QS("Ilse Korr"), {{QS("role"), QS("Antagonist")}, {QS("livesIn"), QStringList{harbor}}});
    put(kPois, QS("The Drowned Bell"), {});
    const QString mara = put(kChars, QS("Mara Venn"), {{QS("fullName"), QS("Mara Elisabet Venn")}, {QS("role"), QS("Protagonist")}, {QS("age"), QS("31")}, {QS("eyes"), QS("gray")}, {QS("hair"), QS("black, tied back")},
                                                       {QS("livesIn"), QStringList{harbor}}, {QS("origin"), QStringList{salt}}, {QS("relations"), QStringList{tobin, ilse}},
                                                       {QS("background"), QS("Grew up on the salt barges and learned to dive before she could read.")}});
    const QString pic = a.st()->importPicture(mara, QS("picture"), picture(W, QS("mara"), QColor(0x5b, 0x4b, 0x8a)));
    a.set(QS("Mara Venn"), QS("picture"), pic);
}

static void window(const QString &W)
{
    std::printf("== the windows\n");
    AppSettings &as = AppSettings::instance();
    Book a(make(W + QS("/one"), QS("The Drowned Bell"))), b(make(W + QS("/two"), QS("Ash and Lantern"))), c(make(W + QS("/three"), QS("The Last Lantern")));
    fill(a, W);
    c.st()->create(kChars, QString(), QS("Captain Roe"));
    QTranslator german;
    const QString ia = a.index, ib = b.index, ic = c.index;
    // the start of the series in the window
    a.close();
    {
        Window w;
        check(w.openProject(ia), QS("(the first book is open)"));
        SeriesDialog d(w.project(), &w);
        d.show();
        QTest::qWait(50);
        auto *start = d.findChild<QPushButton *>(QS("seriesStart"));
        check(start && !start->isEnabled(), QS("A series needs a title"));
        QTest::keyClicks(d.findChild<QLineEdit *>(QS("seriesNewTitle")), QS("The Salt Roads"));
        shot(&d, QS("1-start"));
        check(start->isEnabled(), QS("With a title it can start"));
        QTest::mouseClick(start, Qt::LeftButton);
        check(w.project()->objects()->world()->active() && w.project()->objects()->world()->sharedCount() == 6, QS("The series begins with this book and its six sheets"));
    }
    a.open(ia);
    b.w()->join(series::readBook(a.folder()), QS("Ash and Lantern"), 2, {}, {}, b.w()->planJoin(series::readBook(a.folder())).fresh);
    b.save();
    b.x->begin(0);
    b.settle();
    // the third one joins by hand
    c.close();
    {
        Window w;
        w.openProject(ic);
        SeriesDialog d(w.project(), &w);
        d.show();
        QTest::qWait(50);
        shot(&d, QS("2-join"));
        SeriesJoinDialog j(w.project(), series::readBook(b.folder()), &d);
        j.show();
        QTest::qWait(50);
        shot(&j, QS("3-join-list"));
        check(j.number()->value() == 3, QS("The next number is offered"), QString::number(j.number()->value()));
        j.join();
        w.project()->save();
    }
    c.open(ic);
    a.compare();
    a.save();
    b.compare();
    b.w()->setStateText(b.find(QS("Mara Venn")), QS("Lost her left arm at the lantern gate. Dives no more."));
    b.w()->makeOwn(b.find(QS("Mara Venn")), QS("f:occupation"));
    b.set(QS("Mara Venn"), QS("occupation"), QS("keeper of the harbor light"));
    b.set(QS("Mara Venn"), QS("background"), QS("Grew up on the salt barges. Her mother kept the harbor light, and Mara was born in the lamp room."));
    b.save();
    c.compare();
    c.w()->setStateText(c.find(QS("Mara Venn")), QS("An old woman in Saltmere, and nobody knows who she was."));
    c.save();
    a.set(QS("Mara Venn"), QS("background"), QS("Grew up on the salt barges and learned to dive before she could read. The bell took her brother."));
    a.w()->setStateText(a.find(QS("Mara Venn")), QS("Bell diver, still whole. She believes that her brother lives."));
    a.save();
    a.compare();
    b.close();
    c.close();
    a.close();

    const auto pictures = [&](const QString &lang) {
        for (const QString &look : {QS("light"), QS("dark")}) {
            as.theme = look;
            as.save();
            theme::apply();
            Window w;
            w.openProject(ia);
            auto *x = seriesui::exchangeOf(w.project());
            check(x != nullptr, QS("(the window exchanges)"));
            if (!x)
                return;
            x->compareNow();
            until([&] { return !x->busy(); });
            ObjectsWindow *ow = ObjectsWindow::open(w.project(), QString(), &w);
            QString mara;
            for (const Object *o : w.project()->objects()->objects())
                if (o->name == QS("Mara Venn"))
                    mara = o->id;
            ow->resize(1100, 860);
            ow->panel()->showObject(mara);
            QTest::qWait(80);
            shot(ow, QS("4-sheet-%1-%2").arg(lang, look));
            if (look == QS("light")) {
                SeriesVersionsDialog v(w.project(), mara, QS("f:background"), &w);
                v.show();
                v.list()->setCurrentItem(v.list()->topLevelItem(1));
                QTest::qWait(50);
                shot(&v, QS("5-versions-%1").arg(lang));
                SeriesDialog d(w.project(), &w);
                d.show();
                QTest::qWait(50);
                shot(&d, QS("6-series-%1").arg(lang));
                if (auto *in = w.findChild<Inspector *>()) {
                    in->showTab(Inspector::Objects);
                    in->objectsPanel()->showObject(mara);
                }
                QTest::qWait(50);
                shot(&w, QS("7-inspector-%1").arg(lang));
            }
            ow->close();
            QTest::qWait(20);
        }
    };
    pictures(QS("en"));
    if (german.load(QS(":/translations/quillbinder_de.qm")) && QCoreApplication::installTranslator(&german)) {
        pictures(QS("de"));
        QCoreApplication::removeTranslator(&german);
    }
    as.theme = QS("light");
    as.save();
    theme::apply();
}
