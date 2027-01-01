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

#include <atomic>
#include <utility>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace qb {
namespace series {

namespace places {

static QString fileName() { return dataDir() + QStringLiteral("/series-books.json"); }

static QString plain(const QString &folder)
{
    const QString c = QFileInfo(folder).canonicalFilePath();
    return c.isEmpty() ? QDir::cleanPath(QFileInfo(folder).absoluteFilePath()) : c;
}

Hooks &hooks()
{
    static Hooks h;
    return h;
}

static bool there(const QString &folder) { return hooks().there ? hooks().there(folder) : QFileInfo(folder).isDir(); }

bool onNetwork(const QString &folder)
{
    if (hooks().onNetwork)
        return hooks().onNetwork(folder);
#ifdef Q_OS_WIN
    QString p = QDir::toNativeSeparators(folder);
    if (p.startsWith(QLatin1String("\\\\?\\")) && !p.startsWith(QLatin1String("\\\\?\\UNC\\"), Qt::CaseInsensitive))
        p = p.mid(4);
    if (p.startsWith(QLatin1String("\\\\")))
        return true;
    if (p.size() > 1 && p[1] == QLatin1Char(':')) {
        const wchar_t root[] = {wchar_t(p[0].unicode()), L':', L'\\', 0};
        return GetDriveTypeW(root) == DRIVE_REMOTE;
    }
#endif
    return false;
}

bool same(const QString &a, const QString &b)
{
#ifdef Q_OS_WIN
    const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    if (QDir::cleanPath(a).compare(QDir::cleanPath(b), cs) == 0)
        return true;
    if (onNetwork(a) != onNetwork(b))
        return false;
    return plain(a).compare(plain(b), cs) == 0;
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
            } else if (list[i].book == p.book && !onNetwork(list[i].folder) && !QFileInfo::exists(list[i].folder)) {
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
        QString folder, book;
        bool copy = false;    // the book that is open here, in another folder
        bool allowed = false; // the second round: an encrypted book that may be read
        Stamps known;
        bool there = false, gone = false;
        crypto::ProjectSettings settings;
        Peer peer;
    };
    QList<One> books;
    std::atomic_bool left{false};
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
        m_work->left = true;
        m_thread->disconnect(this);
        if (m_thread->wait(1500)) {
            delete m_thread;
        } else { // (it waits for a computer that does not answer: it ends by itself, and closing does not wait for it)
            connect(m_thread, &QThread::finished, m_thread, &QObject::deleteLater);
            if (m_thread->isFinished())
                m_thread->deleteLater();
        }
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

static bool isBook(const Peer &peer, const QString &book) { return peer.problem == Peer::Locked || (peer.problem == Peer::Ok && peer.book() == book); }

void Exchange::begin(int delayMs)
{
    World *w = world();
    if (!w || (w->state() != World::State::Active && w->state() != World::State::Paused))
        return;
    noteHere();
    // the same book in another folder (a copy, a restored backup): which one counts is for the writer to say
    m_copy.clear();
    m_far.clear();
    bool here = true;
    QString other;
    for (const Place &p : places::all()) {
        if (p.book != w->book() || p.series != w->id())
            continue;
        if (places::same(p.folder, m_project->folderPath()))
            here = !p.replaced;
        else if (!p.replaced && places::onNetwork(p.folder))
            m_far << p.folder;
        else if (!p.replaced && QFileInfo(p.folder + QLatin1Char('/') + folderName() + QStringLiteral("/series.json")).isFile())
            other = p.folder;
    }
    if (!other.isEmpty()) {
        if (!isBook(readBook(other, nullptr), w->book()))
            other.clear(); // (it became another book, or left the series)
    }
    if (!other.isEmpty()) {
        m_copy = other;
        w->setPaused(true);
        emit copyFound(other);
        return;
    }
    m_notHere = !here && !m_far.isEmpty(); // (the thread finds out)
    if (!here && m_far.isEmpty())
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
    // (which of them are there is for the thread to find out: a folder on another computer can take long to answer)
    for (const QString &f : std::as_const(m_far)) {
        Work::One o;
        o.folder = f;
        o.book = w->book();
        o.copy = true;
        work->books << o;
    }
    for (const Place &p : places::all()) {
        if (p.series != w->id() || p.book == w->book() || p.replaced)
            continue;
        Work::One o;
        o.folder = p.folder;
        o.book = p.book;
        o.known = m_known.value(p.folder);
        work->books << o;
    }
    m_news = News();
    if (work->books.isEmpty()) {
        emit compared();
        return;
    }
    start(work);
}

void Exchange::start(const std::shared_ptr<Work> &work)
{
    m_work = work;
    m_thread = QThread::create([work] {
        for (Work::One &o : work->books) {
            if (work->left)
                return;
            if (!o.allowed) {
                o.there = places::there(o.folder);
                if (!o.there) {
                    o.gone = o.copy && places::there(QFileInfo(o.folder).path());
                    continue;
                }
                if (o.copy && !QFileInfo(o.folder + QLatin1Char('/') + folderName() + QStringLiteral("/series.json")).isFile()) {
                    o.there = false;
                    continue;
                }
                o.settings = crypto::settingsOf(o.folder);
                if (o.settings.isEncryptedFolder() && !o.copy)
                    continue; // (the key store is asked by the window)
            }
            o.peer = readBook(o.folder, o.copy ? nullptr : &o.known);
        }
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
    if (w && w->active() && work) {
        QString copy;
        for (const Work::One &o : std::as_const(work->books)) {
            if (!o.copy)
                continue;
            m_far.removeAll(o.folder);
            if (o.gone)
                places::forget(o.folder); // (the computer is there, the folder is not: the book was moved here)
            else if (o.there && isBook(o.peer, w->book()))
                copy = o.folder;
        }
        if (!copy.isEmpty()) {
            m_copy = copy;
            m_again = false;
            w->setPaused(true);
            emit copyFound(copy);
            emit compared();
            return;
        }
        if (m_notHere && m_far.isEmpty()) {
            m_notHere = false;
            places::setReplaced(m_project->folderPath(), false);
        }
        // (a book that is known at two places: the one that is there counts)
        for (const Work::One &o : std::as_const(work->books)) {
            if (o.copy || o.there)
                continue;
            BookState &s = m_states[o.book];
            s.book = o.book;
            s.folder = o.folder;
            s.problem = Peer::NotThere;
        }
        auto next = std::make_shared<Work>();
        for (Work::One &o : work->books) {
            if (o.copy || !o.there)
                continue;
            BookState &s = m_states[o.book];
            s.book = o.book;
            s.folder = o.folder;
            if (o.settings.isEncryptedFolder() && !o.allowed) {
                // (the key store is asked once; later only whether the book was opened meanwhile)
                if (!crypto::unlockedHere(o.settings.recipients) && (m_asked.contains(o.folder) || accessOf(o.folder) != Peer::Ok)) {
                    m_asked.insert(o.folder);
                    s.problem = Peer::Locked;
                    continue;
                }
                s.asksPlain = !w->plainAllowed() && !m_project->isEncrypted();
                if (s.asksPlain) {
                    s.problem = Peer::Ok;
                    continue;
                }
                o.allowed = true;
                next->books << o;
                continue;
            }
            s.asksPlain = false;
            if (o.peer.problem != Peer::Ok) {
                s.problem = o.peer.problem;
                continue;
            }
            const News n = w->take(o.peer);
            if (!n.again)
                m_known.insert(o.folder, o.known);
            m_news.add(n);
            if (o.peer.book() != o.book)
                s.problem = Peer::NotThere;
            BookState &r = m_states[o.peer.book()]; // (another book may lie there now)
            r.book = o.peer.book();
            r.folder = o.folder;
            r.problem = Peer::Ok;
            r.compared = QDateTime::currentDateTime();
        }
        if (!next->books.isEmpty()) {
            start(next);
            return;
        }
    }
    m_last.start();
    const News all = std::exchange(m_news, News());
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
