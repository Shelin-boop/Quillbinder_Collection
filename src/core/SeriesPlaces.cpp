#include "core/SeriesPlaces.h"

#include "core/Objects.h"
#include "core/Paths.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/crypto/ProjectCrypto.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QThread>

namespace qb {
namespace series {

namespace places {

static QString fileName() { return dataDir() + QStringLiteral("/series-books.json"); }

static QString plain(const QString &folder)
{
    const QString c = QFileInfo(folder).canonicalFilePath();
    return c.isEmpty() ? QDir::cleanPath(QFileInfo(folder).absoluteFilePath()) : c;
}

bool same(const QString &a, const QString &b)
{
#ifdef Q_OS_WIN
    return plain(a).compare(plain(b), Qt::CaseInsensitive) == 0;
#else
    return plain(a) == plain(b);
#endif
}

QList<Place> all()
{
    QList<Place> out;
    QFile f(fileName());
    if (!f.open(QIODevice::ReadOnly))
        return out;
    for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("books")).toArray()) {
        const QJsonObject o = v.toObject();
        Place p;
        p.series = o.value(QStringLiteral("series")).toString();
        p.book = o.value(QStringLiteral("book")).toString();
        p.seriesTitle = o.value(QStringLiteral("seriesTitle")).toString();
        p.title = o.value(QStringLiteral("title")).toString();
        p.folder = o.value(QStringLiteral("folder")).toString();
        p.file = o.value(QStringLiteral("file")).toString();
        p.replaced = o.value(QStringLiteral("replaced")).toBool();
        if (!p.series.isEmpty() && !p.book.isEmpty() && !p.folder.isEmpty())
            out << p;
    }
    return out;
}

static void change(const std::function<void(QList<Place> &)> &how)
{
    QDir().mkpath(dataDir());
    QLockFile lock(fileName() + QStringLiteral(".lock")); // (two windows of the program)
    lock.setStaleLockTime(5000);
    lock.tryLock(2000);
    QList<Place> list = all();
    how(list);
    QJsonArray a;
    for (const Place &p : std::as_const(list)) {
        QJsonObject o{{QStringLiteral("series"), p.series}, {QStringLiteral("book"), p.book}, {QStringLiteral("seriesTitle"), p.seriesTitle},
                      {QStringLiteral("title"), p.title},   {QStringLiteral("folder"), p.folder}, {QStringLiteral("file"), p.file}};
        if (p.replaced)
            o.insert(QStringLiteral("replaced"), true);
        a << o;
    }
    const QByteArray data = QJsonDocument(QJsonObject{{QStringLiteral("format"), 1}, {QStringLiteral("books"), a}}).toJson();
    QFile now(fileName());
    if (now.open(QIODevice::ReadOnly) && now.readAll() == data)
        return;
    now.close();
    QSaveFile f(fileName());
    if (f.open(QIODevice::WriteOnly) && safesave::write(f, data) >= 0)
        safesave::commit(f);
}

void note(const Place &p)
{
    change([&](QList<Place> &list) {
        bool replaced = p.replaced;
        for (qsizetype i = list.size() - 1; i >= 0; --i) {
            if (same(list[i].folder, p.folder)) {
                replaced = replaced || (list[i].replaced && list[i].book == p.book);
                list.removeAt(i);
            } else if (list[i].book == p.book && !QFileInfo::exists(list[i].folder)) {
                list.removeAt(i); // (it was moved here)
            }
        }
        Place n = p;
        n.replaced = replaced;
        list << n;
    });
}

void setReplaced(const QString &folder, bool on)
{
    change([&](QList<Place> &list) {
        for (Place &p : list)
            if (same(p.folder, folder))
                p.replaced = on;
    });
}

void forget(const QString &folder)
{
    change([&](QList<Place> &list) { list.removeIf([&](const Place &p) { return same(p.folder, folder); }); });
}

} // namespace places

struct Exchange::Work {
    struct One {
        QString folder;
        Stamps known;
        Peer peer;
    };
    QList<One> books;
};

Exchange::Exchange(Project *project, QObject *parent) : QObject(parent), m_project(project)
{
    setObjectName(QStringLiteral("seriesExchange"));
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &Exchange::look);
}

Exchange::~Exchange()
{
    if (m_thread) {
        m_thread->disconnect(this);
        m_thread->wait();
        delete m_thread;
    }
}

World *Exchange::world() const { return m_project ? m_project->objects()->world() : nullptr; }

void Exchange::noteHere()
{
    World *w = world();
    if (!w || (w->state() != World::State::Active && w->state() != World::State::Paused))
        return;
    places::note(Place{w->id(), w->book(), w->title(), w->bookTitle(w->book()), m_project->folderPath(), m_project->displayFile(), false});
}

void Exchange::begin(int delayMs)
{
    World *w = world();
    if (!w || (w->state() != World::State::Active && w->state() != World::State::Paused))
        return;
    noteHere();
    // the same book in another folder (a copy, a restored backup): which one counts is for the writer to say
    m_copy.clear();
    bool here = true;
    QString other;
    for (const Place &p : places::all()) {
        if (p.book != w->book() || p.series != w->id())
            continue;
        if (places::same(p.folder, m_project->folderPath()))
            here = !p.replaced;
        else if (!p.replaced && QFileInfo(p.folder + QLatin1Char('/') + folderName() + QStringLiteral("/series.json")).isFile())
            other = p.folder;
    }
    if (!other.isEmpty()) {
        const Peer peer = readBook(other, nullptr);
        if (peer.problem != Peer::Locked && (peer.problem != Peer::Ok || peer.book() != w->book()))
            other.clear(); // (it became another book, or left the series)
    }
    if (!other.isEmpty()) {
        m_copy = other;
        w->setPaused(true);
        emit copyFound(other);
        return;
    }
    if (!here)
        places::setReplaced(m_project->folderPath(), false); // (the one that counted is gone)
    w->setPaused(false);
    // (of two devices of a shared project that are on together, one is the first to take the news over: the other one finds them done)
    m_timer.start(delayMs + (m_project->isFollower() && delayMs > 0 ? QRandomGenerator::global()->bounded(6000) : 0));
}

void Exchange::decideCopy(Copy what)
{
    World *w = world();
    if (!w || m_copy.isEmpty())
        return;
    const QString other = m_copy;
    m_copy.clear();
    switch (what) {
    case Copy::ThisOne:
        places::setReplaced(other, true);
        places::setReplaced(m_project->folderPath(), false);
        w->setPaused(false);
        break;
    case Copy::Further:
        w->becomeFurther();
        break;
    case Copy::Neither:
        places::forget(m_project->folderPath());
        w->leave();
        return;
    }
    noteHere();
    compareNow();
}

void Exchange::soon()
{
    if (m_timer.isActive() || (m_last.isValid() && m_last.elapsed() < 5000))
        return;
    if (World *w = world(); w && w->active())
        m_timer.start(m_project->isFollower() ? 1000 + QRandomGenerator::global()->bounded(4000) : 200);
}

void Exchange::compareNow()
{
    m_timer.stop();
    look();
}

void Exchange::look()
{
    World *w = world();
    if (!w || !w->active() || m_project->liveReadOnly())
        return;
    if (m_thread) {
        m_again = true;
        return;
    }
    m_last.start();
    auto work = std::make_shared<Work>();
    for (const Book &b : w->books())
        if (!b.here && !m_states.contains(b.id))
            m_states.insert(b.id, BookState{b.id, QString(), Peer::NotThere, false, QDateTime()});
    for (const Place &p : places::all()) {
        if (p.series != w->id() || p.book == w->book() || p.replaced)
            continue;
        BookState &s = m_states[p.book];
        s.book = p.book;
        s.folder = p.folder;
        s.problem = Peer::NotThere;
        if (!QFileInfo(p.folder).isDir())
            continue;
        const crypto::ProjectSettings cs = crypto::settingsOf(p.folder);
        if (cs.isEncryptedFolder()) {
            // (the key store is asked once; later only whether the book was opened meanwhile)
            if (!crypto::unlockedHere(cs.recipients) && (m_asked.contains(p.folder) || accessOf(p.folder) != Peer::Ok)) {
                m_asked.insert(p.folder);
                s.problem = Peer::Locked;
                continue;
            }
            s.asksPlain = !w->plainAllowed() && !m_project->isEncrypted();
            if (s.asksPlain) {
                s.problem = Peer::Ok;
                continue;
            }
        } else {
            s.asksPlain = false;
        }
        work->books << Work::One{p.folder, m_known.value(p.folder), Peer()};
    }
    if (work->books.isEmpty()) {
        emit compared();
        return;
    }
    m_work = work;
    m_thread = QThread::create([work] {
        for (Work::One &o : work->books)
            o.peer = readBook(o.folder, &o.known);
    });
    connect(m_thread, &QThread::finished, this, &Exchange::finish);
    m_thread->start(QThread::LowPriority);
}

void Exchange::finish()
{
    const std::shared_ptr<Work> work = std::move(m_work);
    m_work.reset();
    m_thread->deleteLater();
    m_thread = nullptr;
    World *w = world();
    News all;
    if (w && w->active() && work) {
        for (Work::One &o : work->books) {
            BookState &s = m_states[o.peer.head.id.isEmpty() ? QString() : o.peer.book()];
            QString book = o.peer.book();
            if (o.peer.problem != Peer::Ok) {
                for (BookState &x : m_states)
                    if (x.folder == o.folder)
                        x.problem = o.peer.problem;
                continue;
            }
            const News n = w->take(o.peer);
            if (!n.again)
                m_known.insert(o.folder, o.known);
            all.add(n);
            s.book = book;
            s.folder = o.folder;
            s.problem = Peer::Ok;
            s.compared = QDateTime::currentDateTime();
        }
        m_states.remove(QString());
    }
    m_last.start();
    if (!all.isEmpty())
        emit news(all);
    emit compared();
    if (m_again) {
        m_again = false;
        m_timer.start(200);
    }
}

BookState Exchange::stateOf(const QString &book) const { return m_states.value(book, BookState{book, QString(), Peer::NotThere, false, QDateTime()}); }

bool Exchange::setPlace(const QString &book, const QString &folder, QString *error)
{
    World *w = world();
    if (!w)
        return false;
    const auto no = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    const Peer::Problem a = accessOf(folder);
    const Peer p = a == Peer::Ok ? readBook(folder) : Peer();
    if (a == Peer::Locked)
        return no(tr("This project is encrypted and cannot be opened on this device now. Open it once, then try again."));
    if (a != Peer::Ok || p.problem == Peer::Damaged || p.problem == Peer::NotThere)
        return no(tr("This project cannot be read."));
    if (p.problem == Peer::NoSeries || p.series() != w->id())
        return no(tr("This project is no book of the series “%1”.").arg(w->title()));
    if (p.book() != book)
        return no(tr("This project is another book of the series: “%1”.").arg(w->bookTitle(p.book()).isEmpty() ? QFileInfo(folder).completeBaseName() : w->bookTitle(p.book())));
    places::note(Place{w->id(), book, w->title(), w->bookTitle(book), folder, folder, false});
    m_known.remove(folder);
    compareNow();
    return true;
}

} // namespace series
} // namespace qb
