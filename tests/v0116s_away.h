// (a part of v0116s_tests.cpp: a book of the series on another computer that does not answer, or only after a long time. The window goes on all the while)
static void away(const QString &W)
{
    std::printf("== a book on a computer that does not answer\n");
    const QString mara = QS("Mara Venn");
    Pair s;
    // a third book that is far away: each look at its folder takes two seconds and a half
    const QString distant = W + QS("/far/Part 3");
    std::atomic_int looks{0};
    std::atomic_bool on{false};
    std::atomic<QThread *> who{nullptr};
    series::places::hooks().onNetwork = [W](const QString &f) { return f.startsWith(W + QS("/far")) || f.startsWith(QLatin1String("//")); };
    series::places::hooks().there = [&, W](const QString &f) {
        if (!f.startsWith(W + QS("/far")))
            return QFileInfo(f).isDir();
        ++looks;
        who = QThread::currentThread();
        for (int i = 0; i < 25 && !on; ++i)
            QThread::msleep(100);
        return on && QFileInfo(f).isDir();
    };
    const QString seriesId = s.a.w()->id(), name = s.a.w()->title();
    const auto place = [&](const QString &folder, const QString &book, bool replaced = false) {
        series::places::note(series::Place{seriesId, book, name, QS("Part 3"), folder, folder, replaced});
    };
    place(distant, QS("third"));
    s.b.set(mara, QS("eyes"), QS("green"));
    s.b.save();
    QElapsedTimer t;
    t.start();
    s.a.x->compareNow();
    const qint64 asked = t.elapsed();
    int beats = 0;
    QTimer beat;
    QObject::connect(&beat, &QTimer::timeout, &beat, [&] { ++beats; });
    beat.start(50);
    until([&] { return !s.a.x->busy(); });
    beat.stop();
    check(asked < 500 && looks > 0 && who != QThread::currentThread(), QS("The window does not wait for a computer that does not answer: it asks a thread"), QS("%1 ms, %2 looks").arg(asked).arg(looks.load()));
    check(beats > 15 && t.elapsed() >= 2000, QS("... and the writer can go on writing meanwhile"), QS("%1 beats in %2 ms").arg(beats).arg(t.elapsed()));
    check(s.a.x->stateOf(QS("third")).problem == series::Peer::NotThere && s.a.text(mara, QS("eyes")) == QS("green"), QS("The book is \"not reachable now\", and the news of the others come all the same"));

    std::printf("== closing while it waits\n");
    s.a.x->compareNow();
    QTest::qWait(50);
    t.start();
    s.a.x.reset();
    check(t.elapsed() < 2200, QS("Closing the project does not wait for the other computer"), QS("%1 ms").arg(t.elapsed()));

    std::printf("== the same book on another computer\n");
    const QString index = s.a.index, folder = s.a.folder(), id = s.a.w()->book(), twin = W + QS("/far/Part 1");
    s.a.save();
    s.a.p.reset();
    copyFolder(folder, twin);
    series::places::forget(distant);
    place(twin, id);
    looks = 0;
    s.a.open(index, false);
    QSignalSpy found(s.a.x.get(), &series::Exchange::copyFound);
    t.start();
    s.a.x->begin(0);
    check(t.elapsed() < 500 && looks == 0, QS("Opening the book does not wait for it either"), QS("%1 ms").arg(t.elapsed()));
    s.a.settle();
    const auto known = [&](const QString &f) {
        for (const series::Place &p : series::places::all())
            if (p.folder == f)
                return true;
        return false;
    };
    check(s.a.w()->active() && found.isEmpty() && known(twin), QS("Not reachable: no question, and its place is kept"));
    s.a.close();
    on = true;
    s.a.open(index, false);
    QSignalSpy again(s.a.x.get(), &series::Exchange::copyFound);
    s.a.x->begin(0);
    s.a.settle();
    check(again.count() == 1 && s.a.w()->state() == WS::Paused && s.a.x->copyAt() == twin, QS("Reachable again: the writer is asked which of the two counts"));
    s.a.x->decideCopy(series::Exchange::Copy::ThisOne);
    s.a.settle();
    check(s.a.w()->active(), QS("... and the answer is taken"));
    s.a.close();
    // it was moved here: the computer is there, its folder is not
    series::places::setReplaced(twin, false);
    QDir(twin).removeRecursively();
    s.a.open(index);
    check(s.a.w()->active() && !known(twin), QS("The folder is gone from there: its place is forgotten"));

    std::printf("== a real address where nobody answers\n");
    series::places::hooks() = {};
    place(QS("//192.0.2.1/books/Part 3"), QS("third")); // (an address for examples, RFC 5737)
    t.start();
    s.a.x->compareNow();
    s.b.open(s.b.index, false);
    s.b.x->begin(0);
    const qint64 both = t.elapsed();
    check(both < 3000, QS("Opening a book and looking at the others with such an address: the window goes on"), QS("%1 ms").arg(both));
#ifdef Q_OS_WIN
    check(series::places::onNetwork(QS("//192.0.2.1/books")) && series::places::onNetwork(QS("\\\\nas\\books\\Part 2")) && series::places::onNetwork(QS("\\\\?\\UNC\\nas\\books")) && !series::places::onNetwork(QDir::tempPath())
              && !series::places::onNetwork(QS("\\\\?\\C:\\Books")),
          QS("Windows: an address of the network is known by its look, a drive of this computer is none"));
    const QString up = s.a.folder().toUpper();
    check(series::places::same(up, s.a.folder()) && series::places::same(QDir::toNativeSeparators(up), s.a.folder()), QS("Windows: capitals and the kind of slash do not count in a folder's name"), up);
#endif
    t.start();
    s.b.close();
    s.a.close();
    check(t.elapsed() < 6000, QS("... and so does closing"), QS("%1 ms").arg(t.elapsed()));
}

#ifdef Q_OS_WIN
#include <qt_windows.h>
// Windows alone: a file that another program holds open cannot be read, or cannot be replaced, until it is free again
static void held(const QString &)
{
    std::printf("== Windows: files that are held for a moment\n");
    const QString mara = QS("Mara Venn");
    Pair s;
    const QString other = s.b.w()->book(), dir = s.b.folder() + QS("/tooldata/series/");
    const auto hold = [](const QString &file, DWORD share) {
        return CreateFileW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(file).utf16()), GENERIC_READ, share, nullptr, OPEN_EXISTING, 0, nullptr);
    };
    s.b.set(mara, QS("eyes"), QS("green"));
    s.b.save();
    QStringList sheets;
    for (const QString &f : QDir(dir).entryList({QS("*.json")}, QDir::Files))
        if (f != QLatin1String("series.json"))
            sheets << dir + f;
    QList<HANDLE> handles;
    for (const QString &f : std::as_const(sheets))
        handles << hold(f, 0);
    check(!handles.isEmpty() && !handles.contains(INVALID_HANDLE_VALUE), QS("(the sheets of the other book are held)"));
    s.a.compare();
    check(s.a.text(mara, QS("hair")) == QS("black") && s.a.text(mara, QS("eyes")).isEmpty() && s.a.names().size() == 2 && s.a.last.asked.isEmpty(), QS("Sheets that cannot be read now: this book keeps all it has, and nothing counts as deleted"));
    for (const HANDLE h : std::as_const(handles))
        CloseHandle(h);
    s.a.compare();
    check(s.a.text(mara, QS("eyes")) == QS("green"), QS("... and they are read at the next look"), s.a.text(mara, QS("eyes")));
    const HANDLE head = hold(dir + QS("series.json"), 0);
    s.a.compare();
    check(head != INVALID_HANDLE_VALUE && s.a.x->stateOf(other).problem == series::Peer::NotThere, QS("The other book's first file is held: \"not reachable now\""), QString::number(int(s.a.x->stateOf(other).problem)));
    CloseHandle(head);
    s.a.compare();
    check(s.a.x->stateOf(other).problem == series::Peer::Ok, QS("... and reachable again at the next look"));

    // the other way round: this book reads while the other one saves
    handles.clear();
    sheets << dir + QS("series.json");
    for (const QString &f : std::as_const(sheets))
        handles << hold(f, FILE_SHARE_READ | FILE_SHARE_WRITE);
    std::unique_ptr<QThread> reader(QThread::create([handles] {
        QThread::msleep(400);
        for (const HANDLE h : handles)
            CloseHandle(h);
    }));
    reader->start();
    s.b.set(mara, QS("eyes"), QS("gray"));
    const bool saved = s.b.save();
    reader->wait();
    const QString index = s.b.index;
    s.b.close();
    s.b.open(index);
    check(saved && s.b.text(mara, QS("eyes")) == QS("gray"), QS("A book is saved while another window reads its sheets"), s.b.text(mara, QS("eyes")));
    s.a.compare();
    check(s.a.text(mara, QS("eyes")) == QS("gray"), QS("... and the other book has the news"));
}
#endif
