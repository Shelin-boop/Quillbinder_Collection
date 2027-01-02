// (a part of v0116s_tests.cpp: encrypted books, and the windows)

static bool encryptBook(const QString &folder)
{
    namespace pk = crypto::projectkeys;
    QString err;
    const pk::Created c = pk::create(QS("K7T2M"), QS("Ash and Lantern"));
    const bool ok = c.ok && pk::writeFiles(folder, c.files, &err) && crypto::encryptFolder(folder, c.recipients, {}, &err, c.set);
    check(ok, QS("(the book is encrypted)"), c.error + err);
    return ok;
}
// every key that this device has is locked; `away`: and its key store does not answer as it did
static void lockAll(bool away)
{
    const QString store = qEnvironmentVariable("HOME") + QS("/store");
    crypto::projectkeys::lockProjects();
    {
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        for (const crypto::KeyInfo &k : crypto::KeyRing::device().keys())
            crypto::KeyRing::device().lock(k.fingerprint);
    }
    if (away)
        QFile::rename(store, store + QS(".away"));
    else if (QFile::exists(store + QS(".away"))) {
        QFile::remove(store);
        QFile::rename(store + QS(".away"), store);
    }
}
static QByteArray everythingIn(const QString &folder)
{
    QByteArray all;
    QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile f(it.next());
        if (f.open(QIODevice::ReadOnly))
            all += f.readAll();
    }
    return all;
}

static void locked(const QString &)
{
    std::printf("== encrypted books\n");
    if (!crypto::available()) {
        std::printf("   (left out: this build has no encryption)\n");
        return;
    }
    Pair s;
    s.exchange();
    const QString folderB = s.b.folder(), indexB = s.b.index;
    s.b.close();
    if (!encryptBook(folderB))
        return;
    check(crypto::accessFor(folderB) == crypto::Access::Ready, QS("(this device opens it)"));
    s.b.open(indexB);
    if (!s.b.p)
        return;
    check(s.b.w()->active() && s.b.text(QS("Mara Venn"), QS("hair")) == QS("black"), QS("An encrypted book is still a book of its series, with its sheets"));
    s.b.set(QS("Mara Venn"), QS("age"), QS("thirty-one and a secret"));
    s.b.save();
    check(!everythingIn(folderB).contains("thirty-one") && !everythingIn(folderB + QS("/tooldata")).contains("Mara"), QS("What it knows of the series lies encrypted in its folder"));

    // the other book is not encrypted: nothing of an encrypted book comes into it by itself
    s.a.compare();
    series::BookState st = s.a.x->stateOf(s.b.w()->book());
    check(st.asksPlain && s.a.text(QS("Mara Venn"), QS("age")).isEmpty() && !everythingIn(s.a.folder()).contains("thirty-one"), QS("Nothing of an encrypted book comes into one that is not, before the writer allowed it"));
    s.a.set(QS("Mara Venn"), QS("eyes"), QS("gray"));
    s.a.save();
    s.b.compare();
    check(s.b.text(QS("Mara Venn"), QS("eyes")) == QS("gray"), QS("... the other way nobody has to be asked"));
    s.a.w()->setPlainAllowed(true);
    s.a.compare();
    check(s.a.text(QS("Mara Venn"), QS("age")) == QS("thirty-one and a secret"), QS("... and with the writer's yes it comes"));

    // locked: this device cannot open the other book now
    s.b.set(QS("Mara Venn"), QS("hair"), QS("white"));
    s.b.save();
    s.b.close();
    const QString indexA = s.a.index;
    s.a.save();
    s.a.close();
    lockAll(true);
    s.a.open(indexA);
    const QString idB = [&] {
        for (const series::Book &b : s.a.w()->books())
            if (!b.here)
                return b.id;
        return QString();
    }();
    st = s.a.x->stateOf(idB);
    check(st.problem == series::Peer::Locked && s.a.w()->active() && s.a.w()->problem().isEmpty(), QS("A locked book is named as locked, and nothing else is wrong"), QString::number(st.problem));
    check(s.a.text(QS("Mara Venn"), QS("hair")) == QS("black") && s.a.text(QS("Mara Venn"), QS("age")).startsWith(QS("thirty-one")) && s.a.last.isEmpty(), QS("... this book is whole without it"));
    QString err;
    check(!s.a.x->setPlace(idB, folderB, &err) && err.contains(QS("encrypted")), QS("... choosing its folder by hand says so, too"), err);
    s.a.set(QS("Mara Venn"), QS("build"), QS("slight"));
    s.a.save();
    lockAll(false);
    check(crypto::accessFor(folderB) == crypto::Access::Ready, QS("(the key store answers again)"));
    s.a.compare();
    check(s.a.text(QS("Mara Venn"), QS("hair")) == QS("white") && s.a.text(QS("Mara Venn"), QS("build")) == QS("slight"), QS("Opened again, its changes come, and those made meanwhile stay"));
    s.b.open(indexB);
    check(s.b.text(QS("Mara Venn"), QS("build")) == QS("slight"), QS("... and go the other way"));

    // both encrypted: no question
    s.a.w()->setPlainAllowed(false);
    s.a.save();
    s.a.close();
    if (!encryptBook(QFileInfo(indexA).path()))
        return;
    crypto::accessFor(QFileInfo(indexA).path());
    s.a.open(indexA);
    s.b.set(QS("Mara Venn"), QS("role"), QS("Protagonist"));
    s.b.save();
    s.a.compare();
    check(!s.a.x->stateOf(idB).asksPlain && s.a.text(QS("Mara Venn"), QS("role")) == QS("Protagonist"), QS("Two encrypted books share without a question, each with its own key"));
    check(!everythingIn(s.a.folder() + QS("/tooldata")).contains("Mara") && !everythingIn(s.a.folder() + QS("/objects")).contains("Mara"), QS("... and both keep it encrypted"));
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
        auto *title = d.findChild<QLineEdit *>(QS("seriesTitle")); // (the page comes with the focus in this field)
        check(title && title->text() == QS("The Salt Roads"), QS("The window shows the title of the series at once"), title ? title->text() : QString());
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
