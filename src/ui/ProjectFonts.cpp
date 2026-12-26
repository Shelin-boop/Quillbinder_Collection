#include "ui/ProjectFonts.h"

#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/collab/ServiceClient.h"
#include "core/crypto/Vault.h"
#include "text/FontFaces.h"
#include "text/ProjectFontFiles.h"
#include "ui/MindMapScene.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGraphicsView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLocale>
#include <QPlainTextEdit>
#include <QSettings>
#include <QTextDocument>
#include <QTextEdit>
#include <QThread>

#include <algorithm>

namespace qb {

namespace {

constexpr const char *kRemovedFile = "settings/fonts.json"; // {"v": 1, "removed": ["Family", ...]}: shared by all devices of the project

// when a key was pressed last, anywhere in the program: a font is handed over in a pause of the typing
class KeyWatch : public QObject
{
public:
    static KeyWatch &instance()
    {
        static KeyWatch *w = new KeyWatch;
        return *w;
    }
    qint64 since() const { return m_last.isValid() ? m_last.elapsed() : 1000000; }

protected:
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() == QEvent::KeyPress || e->type() == QEvent::InputMethod)
            m_last.start();
        return false;
    }

private:
    KeyWatch() : QObject(qApp) { qApp->installEventFilter(this); }
    QElapsedTimer m_last;
};

// what was found out about the font files of this device, for the whole program run (the main thread)
struct KnownFile {
    qint64 size = -1, time = 0;
    QString name;
    fontfile::Info info;
};
QHash<QString, KnownFile> &knownFiles()
{
    static QHash<QString, KnownFile> h;
    return h;
}

bool known(const QString &path)
{
    const auto it = knownFiles().constFind(path);
    const QFileInfo fi(path);
    return it != knownFiles().constEnd() && it->size == fi.size() && it->time == fi.lastModified().toMSecsSinceEpoch();
}

bool anyOf(const QStringList &a, const QStringList &b)
{
    for (const QString &x : a)
        if (b.contains(x, Qt::CaseInsensitive))
            return true;
    return false;
}

QString listed(const QStringList &l, int max = 6)
{
    if (l.size() <= max)
        return l.join(QStringLiteral(", "));
    return ProjectFonts::tr("%1 and %n more", nullptr, int(l.size()) - max).arg(l.mid(0, max).join(QStringLiteral(", ")));
}

} // namespace

ProjectFonts::Delays &ProjectFonts::delays()
{
    static Delays d;
    return d;
}

QString ProjectFonts::licenseText()
{
    return tr("The fonts go to all devices and people of this project. You are responsible for being allowed to use them there: the license "
              "of each font says what is allowed.");
}

ProjectFonts::ProjectFonts(Project *project, collab::ServiceClient *client, QObject *parent)
    : QObject(parent), m_project(project), m_client(client), m_folder(project->folderPath()), m_shared(client != nullptr)
{
    m_scan = std::make_shared<fontuse::Scan>(m_folder);
    m_halt = std::make_shared<std::atomic<bool>>(false);
    for (QTimer *t : {&m_readTimer, &m_sliceTimer, &m_addTimer})
        t->setSingleShot(true);
    connect(&m_readTimer, &QTimer::timeout, this, &ProjectFonts::startReading);
    connect(&m_sliceTimer, &QTimer::timeout, this, &ProjectFonts::readSlice);
    connect(&m_addTimer, &QTimer::timeout, this, &ProjectFonts::addStep);
    connect(&m_sendTimer, &QTimer::timeout, this, &ProjectFonts::sendNext);
    if (m_client) {
        KeyWatch::instance();
        connect(m_client, &collab::ServiceClient::stateChanged, this, [this, was = canChange()]() mutable {
            if (canChange() == was)
                return;
            was = canChange();
            if (was && !m_toSend.isEmpty() && answer() == Answer::Send)
                m_sendTimer.start(delays().step);
            emit changed(); // (the connection came or went: the question shows only while it can be answered)
        });
    }
}

ProjectFonts::~ProjectFonts() { stop(); }

void ProjectFonts::start(const QStringList &left)
{
    m_left = left;
    if (!m_left.isEmpty())
        m_addTimer.start(0);
    m_readTimer.start(delays().open);
}

void ProjectFonts::stop()
{
    if (m_stopped)
        return;
    m_stopped = true;
    for (QTimer *t : {&m_readTimer, &m_sliceTimer, &m_addTimer, &m_sendTimer})
        t->stop();
    *m_halt = true;
    join();
}

void ProjectFonts::join()
{
    if (!m_thread)
        return;
    disconnect(m_thread, nullptr, this, nullptr);
    m_thread->wait(); // (it looks at m_halt after every file)
    delete m_thread;
    m_thread = nullptr;
}

// ---------------------------------------------------------------- the fonts in the project's folder

void ProjectFonts::addStep()
{
    if (m_stopped || m_left.isEmpty())
        return;
    const QString path = m_left.takeFirst();
    QString why;
    if (projectfonts::add(path, &why) == projectfonts::Added::Registered)
        m_arrived << projectfonts::look(path).info.families();
    if (!m_left.isEmpty()) {
        m_addTimer.start(10);
        return;
    }
    if (!m_arrived.isEmpty()) {
        fontfaces::fontsAdded(); // (the designs of the new fonts get families of their own)
        arrived(projectfonts::familiesNow(std::exchange(m_arrived, {})));
    }
}

void ProjectFonts::arrived(const QStringList &families)
{
    const QStringList were = missing();
    layOutAnew(families, m_project);
    if (m_evaluated) {
        evaluate();
        QStringList now;
        const QStringList still = missing();
        for (const QString &f : were)
            if (!still.contains(f))
                now << f;
        if (!now.isEmpty())
            emit note(tr("New fonts from another device: %1.").arg(listed(now)), 8000);
    }
}

void ProjectFonts::applied(const QStringList &paths, bool own)
{
    if (m_stopped)
        return;
    bool fonts = false, texts = false;
    for (const QString &p : paths) {
        if (p.startsWith(fontfile::folderName() + QLatin1Char('/'))) {
            fonts = true;
            const QString path = m_folder + QLatin1Char('/') + p;
            if (QFileInfo::exists(path) && !m_left.contains(path))
                m_left << path;
        } else if (p == QLatin1String(kRemovedFile)) {
            fonts = true;
        } else {
            texts = true;
        }
    }
    if (!m_left.isEmpty() && !m_addTimer.isActive())
        m_addTimer.start(0);
    if (fonts && m_evaluated)
        QTimer::singleShot(0, this, [this] {
            if (!m_stopped)
                evaluate();
        });
    if (texts) {
        const int ms = own ? delays().own : delays().others;
        if (!m_readTimer.isActive() || m_readTimer.remainingTime() > ms)
            m_readTimer.start(ms);
    }
}

// ---------------------------------------------------------------- which fonts the project uses

void ProjectFonts::readNow() { m_readTimer.start(0); }

void ProjectFonts::startReading()
{
    if (m_stopped || !m_project)
        return;
    if (m_reading) {
        m_again = true;
        return;
    }
    m_reading = true;
    if (vault::active() && vault::seals(m_project->indexPath())) {
        // an encrypted project is read here, a few milliseconds at a time: its key may have to be asked for, which a thread cannot
        m_scan->start();
        m_sliceTimer.start(0);
        return;
    }
    m_thread = QThread::create([scan = m_scan, halt = m_halt] {
        scan->start();
        while (!*halt && scan->next())
            ;
    });
    connect(m_thread, &QThread::finished, this, [this] {
        join();
        readingDone();
    });
    m_thread->start(QThread::LowestPriority);
}

void ProjectFonts::readSlice()
{
    if (m_stopped)
        return;
    if (!keysPaused()) {
        m_sliceTimer.start(300);
        return;
    }
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 6)
        if (!m_scan->next()) {
            readingDone();
            return;
        }
    m_sliceTimer.start(20);
}

// the files behind the fonts in use are read and their checksums worked out, once per program run
void ProjectFonts::readingDone()
{
    if (m_stopped)
        return;
    QStringList paths;
    if (m_shared) {
        const QHash<QString, int> used = m_scan->result();
        for (auto it = used.constBegin(); it != used.constEnd(); ++it)
            for (const QString &p : localFiles(it.key()))
                if (!known(p) && !paths.contains(p))
                    paths << p;
    }
    if (paths.isEmpty()) {
        hashingDone();
        return;
    }
    m_hashed = std::make_shared<QHash<QString, Local>>();
    m_thread = QThread::create([paths, out = m_hashed, halt = m_halt] {
        for (const QString &p : paths) {
            if (*halt)
                return;
            const QFileInfo fi(p);
            Local l;
            l.size = fi.size();
            l.time = fi.lastModified().toMSecsSinceEpoch();
            QFile f(p);
            if (fi.size() > fontfile::kMaxBytes)
                l.info.error = QStringLiteral("larger than 64 MiB");
            else if (!f.open(QIODevice::ReadOnly))
                l.info.error = QStringLiteral("not readable");
            else
                l.name = fontfile::nameFor(f.readAll(), &l.info);
            out->insert(p, l);
        }
    });
    connect(m_thread, &QThread::finished, this, [this] {
        join();
        for (auto it = m_hashed->constBegin(); it != m_hashed->constEnd(); ++it)
            knownFiles().insert(it.key(), KnownFile{it->size, it->time, it->name, it->info});
        m_hashed.reset();
        hashingDone();
    });
    m_thread->start(QThread::LowestPriority);
}

void ProjectFonts::hashingDone()
{
    m_reading = false;
    if (m_stopped)
        return;
    m_evaluated = true;
    evaluate();
    emit evaluated();
    if (!m_noted) {
        m_noted = true;
        // one line for each opening, not one for each document; the texts themselves keep the names of their fonts
        const QStringList gone = missing();
        if (!gone.isEmpty())
            emit note(tr("Fonts missing on this device: %1. Their texts keep them and are only shown in another font.").arg(listed(gone))
                          + (m_shared ? QLatin1Char(' ') + tr("The Live Sync menu has the list: Fonts of This Project.") : QString()),
                      15000);
    }
    if (m_again) {
        m_again = false;
        m_readTimer.start(delays().own);
    }
}

// ---------------------------------------------------------------- what is where

// the names a font file can give this family by: as the texts write it, the family of this device, and the family it was made from
QStringList ProjectFonts::namesOf(const QString &family) const
{
    QStringList names{family};
    const fontfaces::Resolved r = fontfaces::resolve(family);
    if (!r.family.isEmpty() && !r.otherDesign && !names.contains(r.family, Qt::CaseInsensitive))
        names << r.family;
    const QHash<QString, QString> made = fontfaces::separatedFamilies();
    for (const QString &n : QStringList(names))
        for (auto it = made.constBegin(); it != made.constEnd(); ++it)
            if (it.key().compare(n, Qt::CaseInsensitive) == 0 && !names.contains(it.value(), Qt::CaseInsensitive))
                names << it.value();
    // Windows lists every design of a font as a family of its own, so nothing is divided there: the font files themselves say which font
    // a design belongs to ("Source Serif 4" for "Source Serif 4 Display")
    const QStringList own = names;
    auto addFrom = [&](const fontfile::Info &info) {
        for (const fontfile::Face &face : info.faces)
            if (anyOf(own, face.families))
                for (const QString &n : face.families)
                    if (!names.contains(n, Qt::CaseInsensitive))
                        names << n;
    };
    for (const projectfonts::Stored &s : projectfonts::stored(m_folder))
        if (s.info.ok)
            addFrom(s.info);
    for (const QString &path : localFiles(family))
        addFrom(knownFiles().value(path).info);
    return names;
}

// the font files of this device behind a family (not the ones a project brought)
QStringList ProjectFonts::localFiles(const QString &family) const
{
    QStringList out;
    if (fontfaces::isGeneric(family))
        return out;
    const fontfaces::Resolved r = fontfaces::resolve(family);
    if (r.family.isEmpty() || r.otherDesign || projectfonts::cameWithProject(r.family))
        return out;
    // all faces of the family, also when text/FontFaces.h divided it into several: the other device divides it in the same way
    QStringList families{r.family};
    const QHash<QString, QString> made = fontfaces::separatedFamilies();
    const QString base = made.value(r.family, r.family);
    if (base != r.family)
        families << base;
    for (auto it = made.constBegin(); it != made.constEnd(); ++it)
        if (it.value() == base && !families.contains(it.key()))
            families << it.key();
    for (const QString &f : std::as_const(families))
        for (const fontfaces::FamilyFile &ff : fontfaces::filesOf(f))
            if (!ff.memory && !out.contains(ff.path))
                out << ff.path;
    std::sort(out.begin(), out.end());
    return out;
}

void ProjectFonts::evaluate()
{
    const QList<projectfonts::Stored> stored = projectfonts::stored(m_folder);
    const QStringList removed = removedList();
    const QHash<QString, int> used = m_scan->result();
    QStringList families = used.keys();
    std::sort(families.begin(), families.end(), [](const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) < 0; });
    QSet<QString> storedNames, claimed;
    for (const projectfonts::Stored &s : stored)
        storedNames.insert(s.file);
    QList<Row> rows;
    QStringList send;
    for (const QString &family : std::as_const(families)) {
        if (fontfaces::isGeneric(family))
            continue;
        Row r;
        r.family = family;
        r.uses = used.value(family);
        r.missing = fontfaces::isMissing(family);
        const QStringList names = namesOf(family);
        r.fromProject = !r.missing && projectfonts::cameWithProject(fontfaces::resolve(family).family);
        for (const projectfonts::Stored &s : stored)
            if (s.info.ok && anyOf(names, s.info.families())) {
                r.files << s.file;
                r.bytes += s.size;
                claimed.insert(s.file);
            }
        QStringList sound; // this device's files that could go
        bool restricted = false, sameVersion = false;
        qint64 bytes = 0;
        for (const QString &p : localFiles(family)) {
            const KnownFile k = knownFiles().value(p);
            if (k.name.isEmpty())
                continue;
            restricted = restricted || k.info.restricted();
            sameVersion = sameVersion || storedNames.contains(k.name);
            if (!storedNames.contains(k.name)) {
                sound << p;
                bytes += k.size;
            }
        }
        const bool isRemoved = anyOf(names, removed);
        if (!r.files.isEmpty()) {
            r.state = State::InProject;
            // a set that is not complete (a device had fewer faces) is completed; another version of the font is not put beside it
            if (sameVersion && !restricted && !isRemoved)
                send << sound;
        } else if (isRemoved) {
            r.state = State::Removed;
        } else if (r.missing) {
            r.state = State::NotHere;
        } else if (restricted) {
            r.state = State::Restricted;
        } else if (sound.isEmpty()) {
            r.state = State::NoFile;
        } else {
            r.state = State::NotSent;
            r.bytes = bytes;
            send << sound;
        }
        rows << r;
    }
    // fonts in the project that nothing uses any more, and files that are not sound
    for (const projectfonts::Stored &s : stored) {
        if (claimed.contains(s.file))
            continue;
        Row r;
        r.files << s.file;
        r.bytes = s.size;
        if (s.info.ok) {
            const QStringList f = s.info.families();
            r.family = f.isEmpty() ? s.file : f.first();
            r.state = State::InProject;
            r.missing = fontfaces::isMissing(r.family);
            r.fromProject = projectfonts::cameWithProject(r.family);
            bool joined = false;
            for (Row &x : rows)
                if (x.uses == 0 && x.family == r.family) {
                    x.files << r.files;
                    x.bytes += r.bytes;
                    joined = true;
                }
            if (joined)
                continue;
        } else {
            r.family = s.file;
            r.state = State::Damaged;
        }
        rows << r;
    }
    send.removeDuplicates();
    if (!m_shared)
        send.clear();
    for (const QString &p : QStringList(send))
        if (m_tried.contains(knownFiles().value(p).name))
            send.removeAll(p);
    m_rows = rows;
    m_toSend = send;
    if (!m_toSend.isEmpty() && answer() == Answer::Send && !m_sendTimer.isActive())
        m_sendTimer.start(delays().step);
    emit changed();
}

QStringList ProjectFonts::missing() const
{
    QStringList out;
    for (const Row &r : m_rows)
        if (r.missing && r.uses > 0)
            out << r.family;
    return out;
}

QStringList ProjectFonts::waiting() const
{
    QStringList out;
    for (const Row &r : m_rows)
        if (r.state == State::NotSent)
            out << r.family;
    return out;
}

qint64 ProjectFonts::waitingBytes() const
{
    qint64 n = 0;
    for (const QString &p : m_toSend)
        n += knownFiles().value(p).size;
    return n;
}

// ---------------------------------------------------------------- the question

static QString answerKey(const collab::ServiceClient *c) { return QStringLiteral("livesync/fonts/") + (c ? c->uuid() : QString()); }

ProjectFonts::Answer ProjectFonts::answer() const
{
    if (!m_client || m_client->uuid().isEmpty())
        return Answer::NotAsked;
    const QString s = QSettings().value(answerKey(m_client)).toString();
    return s == QLatin1String("send") ? Answer::Send : s == QLatin1String("no") ? Answer::DoNotSend : Answer::NotAsked;
}

void ProjectFonts::setAnswer(Answer a)
{
    if (!m_client || m_client->uuid().isEmpty())
        return;
    if (a == Answer::NotAsked)
        QSettings().remove(answerKey(m_client));
    else
        QSettings().setValue(answerKey(m_client), a == Answer::Send ? QStringLiteral("send") : QStringLiteral("no"));
    m_sendTimer.stop();
    if (a == Answer::Send && !m_toSend.isEmpty())
        m_sendTimer.start(delays().step);
    emit changed();
}

bool ProjectFonts::canChange() const { return !m_stopped && m_client && m_client->replicaReady() && !m_client->readOnly(); }

bool ProjectFonts::question() const { return !waiting().isEmpty() && answer() == Answer::NotAsked && canChange(); }

QString ProjectFonts::questionText() const
{
    return tr("This project uses fonts that its other devices may not have: %1 (%n file(s), %2). Without them, lines and pages look different "
              "there.", nullptr, waitingFiles())
               .arg(listed(waiting()), QLocale().formattedDataSize(waitingBytes()))
           + QLatin1Char(' ') + licenseText();
}

// ---------------------------------------------------------------- into the project and out of it

bool ProjectFonts::keysPaused() const { return !m_client || KeyWatch::instance().since() >= delays().idle; }

// one font per change, in a pause of the typing and only when nothing else is on its way
void ProjectFonts::sendNext()
{
    if (m_toSend.isEmpty() || answer() != Answer::Send || !canChange()) {
        m_sendTimer.stop(); // (it starts again with the connection)
        return;
    }
    if (m_client->busy() || !keysPaused())
        return;
    if (!m_sendNoted && !waiting().isEmpty()) {
        m_sendNoted = true;
        emit note(tr("Fonts are sent to the project's other devices: %1.").arg(listed(waiting())), 8000);
    }
    const QString path = m_toSend.takeFirst();
    const KnownFile k = knownFiles().value(path);
    m_tried.insert(k.name);
    QFile f(path);
    QByteArray bytes;
    fontfile::Info info;
    if (f.open(QIODevice::ReadOnly))
        bytes = f.readAll();
    const QString name = fontfile::nameFor(bytes, &info); // (the file may have been changed since it was looked at)
    if (name.isEmpty() || info.restricted())
        return;
    const QString target = m_folder + QLatin1Char('/') + fontfile::folderName() + QLatin1Char('/') + name;
    if (!QFileInfo::exists(target) && safesave::writeFile(target, bytes)) // (taken by the window's follower ...)
        handOver();
}

// ... and handed to Live Sync at once: a file written outside a save would wait for the next one
void ProjectFonts::handOver() { m_client->follower()->capture().flush(); }

QStringList ProjectFonts::removedList() const
{
    QByteArray data;
    QStringList out;
    const QString path = m_folder + QLatin1Char('/') + QLatin1String(kRemovedFile);
    if (!QFileInfo::exists(path) || !vault::readFile(path, &data))
        return out;
    for (const QJsonValue &v : QJsonDocument::fromJson(data).object().value(QStringLiteral("removed")).toArray())
        if (v.isString() && out.size() < 1000)
            out << v.toString();
    return out;
}

bool ProjectFonts::writeRemovedList(const QStringList &families)
{
    const QJsonObject o{{QStringLiteral("v"), 1}, {QStringLiteral("removed"), QJsonArray::fromStringList(families)}};
    return safesave::writeFile(m_folder + QLatin1Char('/') + QLatin1String(kRemovedFile), QJsonDocument(o).toJson());
}

bool ProjectFonts::remove(const QString &family)
{
    if (!canChange())
        return false;
    for (const Row &r : std::as_const(m_rows)) {
        if (r.family != family || r.files.isEmpty())
            continue;
        // first the list, so that no device adds the font again in between
        if (r.state != State::Damaged) {
            QStringList list = removedList();
            for (const QString &n : namesOf(family))
                if (!list.contains(n, Qt::CaseInsensitive))
                    list << n;
            if (!writeRemovedList(list))
                return false;
        }
        for (const QString &file : r.files) {
            m_tried.remove(file);
            safesave::removeFile(m_folder + QLatin1Char('/') + fontfile::folderName() + QLatin1Char('/') + file);
        }
        handOver();
        return true;
    }
    return false;
}

bool ProjectFonts::addAgain(const QString &family)
{
    if (!canChange())
        return false;
    const QStringList names = namesOf(family);
    QStringList list = removedList();
    const qsizetype before = list.size();
    list.removeIf([&names](const QString &n) { return names.contains(n, Qt::CaseInsensitive); });
    m_tried.clear();
    if (list.size() == before || !writeRemovedList(list))
        return false;
    handOver();
    return true;
}

// ---------------------------------------------------------------- what is shown

void layOutAnew(const QStringList &families, Project *project)
{
    if (families.isEmpty())
        return;
    auto in = [&families](const QFont &f) {
        for (const QString &n : f.families())
            if (families.contains(n, Qt::CaseInsensitive) || families.contains(fontfaces::resolve(n).family, Qt::CaseInsensitive))
                return true;
        return false;
    };
    auto uses = [&in](const QTextDocument *doc) {
        if (in(doc->defaultFont()))
            return true;
        for (const QTextFormat &f : doc->allFormats())
            if (f.isCharFormat() && f.hasProperty(QTextFormat::FontFamilies) && in(f.toCharFormat().font()))
                return true;
        return false;
    };
    QSet<QTextDocument *> docs;
    if (project && project->docs())
        for (QTextDocument *d : project->docs()->loadedDocuments())
            docs.insert(d);
    const QWidgetList widgets = QApplication::allWidgets();
    QSet<MindMapScene *> scenes;
    for (QWidget *w : widgets) {
        if (auto *t = qobject_cast<QTextEdit *>(w))
            docs.insert(t->document());
        else if (auto *p = qobject_cast<QPlainTextEdit *>(w))
            docs.insert(p->document());
        else if (auto *g = qobject_cast<QGraphicsView *>(w))
            if (auto *s = qobject_cast<MindMapScene *>(g->scene()))
                scenes.insert(s);
    }
    for (QTextDocument *d : std::as_const(docs))
        if (uses(d))
            d->setDefaultFont(d->defaultFont()); // the layout is made anew; nothing tells the document that its text changed
    for (MindMapScene *s : std::as_const(scenes))
        if (in(QFont(s->board().fontFamily())))
            s->syncAll();
    for (QWidget *w : widgets)
        if (in(w->font())) {
            QEvent e(QEvent::FontChange);
            QApplication::sendEvent(w, &e);
            w->updateGeometry();
            w->update();
        }
}

} // namespace qb
