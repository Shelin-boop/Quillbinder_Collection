#include "core/RevisionMarks.h"

#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/collab/Gate.h"
#include "core/crypto/Vault.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTextBlock>
#include <QTextDocument>
#include <QUuid>

#include <algorithm>
#include <limits>
#include <tuple>

namespace qb {
namespace revision {

namespace {

const QString kFormat = QStringLiteral("quillbinder-revision-mark");
const QString kUnsavedKey = QStringLiteral("revision-marks");
constexpr const char *kKeys[] = {"mark", "rewrite", "cut", "check", "idea"};
constexpr qint64 kLargestFile = 1024 * 1024; // (a file larger than this is no mark of ours)
constexpr int kMostSteps = 200;

QString stamp(const QDateTime &t) { return t.isValid() ? t.toUTC().toString(Qt::ISODate) : QString(); }
QDateTime timeOf(const QJsonValue &v) { return QDateTime::fromString(v.toString(), Qt::ISODate).toLocalTime(); }

// Characters [from, to) of a document, as toPlainText() gives them, without making the whole text
QString piece(const QTextDocument *doc, int from, int to)
{
    QString out;
    to = qMin(to, doc->characterCount() - 1);
    if (from >= to)
        return out;
    for (QTextBlock b = doc->findBlock(from); b.isValid() && b.position() < to; b = b.next()) {
        const QString t = b.text();
        const int a = qMax(0, from - b.position()), e = qMin(int(t.size()), to - b.position());
        if (a < e)
            out += QStringView(t).mid(a, e - a);
        if (b.position() + t.size() < to && b.position() + t.size() >= from)
            out += QLatin1Char('\n');
    }
    for (QChar &c : out)
        if (c == QChar::Nbsp)
            c = QLatin1Char(' ');
        else if (c == QChar(0xfdd0) || c == QChar(0xfdd1) || c == QChar::ParagraphSeparator || c == QChar::LineSeparator)
            c = QLatin1Char('\n');
    return out;
}

// How much of the words around a passage is there at [s, e) of the text
int around(const QString &text, int s, int e, const Anchor &a)
{
    int n = 0, m = 0;
    while (n < a.before.size() && n < s && a.before.at(a.before.size() - 1 - n) == text.at(s - 1 - n))
        ++n;
    while (m < a.after.size() && e + m < text.size() && a.after.at(m) == text.at(e + m))
        ++m;
    return n + m;
}

QList<int> occurrences(const QString &text, const QString &what, int most = 3000)
{
    QList<int> out;
    if (what.isEmpty())
        return out;
    for (int i = int(text.indexOf(what)); i >= 0 && out.size() < most; i = int(text.indexOf(what, i + 1)))
        out << i;
    return out;
}

int nearest(const QList<int> &places, int to)
{
    int best = -1;
    for (int p : places)
        if (best < 0 || qAbs(p - to) < qAbs(best - to))
            best = p;
    return best;
}

} // namespace

QList<Kind> allKinds() { return {Kind::Mark, Kind::Rewrite, Kind::Cut, Kind::Check, Kind::Idea}; }
QString kindKey(Kind k) { return QLatin1String(kKeys[int(k)]); }

Kind kindFromKey(const QString &key)
{
    for (Kind k : allKinds())
        if (key == kindKey(k))
            return k;
    return Kind::Mark;
}

QString kindName(Kind k)
{
    switch (k) {
    case Kind::Rewrite: return QCoreApplication::translate("qb::revision", "Rewrite");
    case Kind::Cut: return QCoreApplication::translate("qb::revision", "Cut");
    case Kind::Check: return QCoreApplication::translate("qb::revision", "Check");
    case Kind::Idea: return QCoreApplication::translate("qb::revision", "Idea");
    case Kind::Mark: break;
    }
    return QCoreApplication::translate("qb::revision", "Mark");
}

QColor kindColor(Kind k, bool dark)
{
    switch (k) {
    case Kind::Rewrite: return dark ? QColor(0x7a, 0x4e, 0x22) : QColor(0xff, 0xcf, 0x9e);
    case Kind::Cut: return dark ? QColor(0x7a, 0x38, 0x38) : QColor(0xff, 0xc0, 0xbd);
    case Kind::Check: return dark ? QColor(0x2b, 0x55, 0x78) : QColor(0xbd, 0xdc, 0xf8);
    case Kind::Idea: return dark ? QColor(0x38, 0x63, 0x2c) : QColor(0xc9, 0xea, 0xbc);
    case Kind::Mark: break;
    }
    return dark ? QColor(0x6e, 0x5f, 0x1c) : QColor(0xff, 0xe8, 0x8c);
}

QColor kindLine(Kind k)
{
    switch (k) {
    case Kind::Rewrite: return QColor(0xe0, 0x78, 0x1e);
    case Kind::Cut: return QColor(0xd8, 0x43, 0x3c);
    case Kind::Check: return QColor(0x2f, 0x86, 0xd0);
    case Kind::Idea: return QColor(0x4a, 0x9e, 0x35);
    case Kind::Mark: break;
    }
    return QColor(0xd6, 0xa8, 0x00);
}

Anchor anchorAt(const QString &text, int start, int end)
{
    Anchor a;
    a.start = qBound(0, start, int(text.size()));
    a.end = qBound(a.start, end, qMin(int(text.size()), a.start + kLongestPassage));
    a.passage = text.mid(a.start, a.end - a.start);
    a.before = text.mid(qMax(0, a.start - kContext), qMin(a.start, kContext));
    a.after = text.mid(a.end, kContext);
    return a;
}

Place find(const QString &text, const Anchor &a, bool strict)
{
    const int n = int(text.size()), len = int(a.passage.size());
    Place weak;
    bool likely = false; // ... the same words, but other ones around them
    // the same words, where most of the words around them are the same too
    if (len > 0) {
        const QList<int> all = occurrences(text, a.passage);
        int best = -1, points = -1;
        for (int i : all) {
            const int p = around(text, i, i + len, a);
            if (p > points || (p == points && qAbs(i - a.start) < qAbs(best - a.start))) {
                best = i;
                points = p;
            }
        }
        if (best >= 0) {
            const Place at{Place::Exact, best, best + len};
            const bool whole = points == a.before.size() + a.after.size();
            if (strict) {
                if (points >= 32 || (len >= 12 && points >= 16) || len >= 40)
                    return at;
            } else if (points >= 12 || whole) {
                return at;
            }
            likely = len >= 30 || (all.size() == 1 && len >= 8);
            if (likely || all.size() == 1 || qAbs(best - a.start) < 200)
                weak = at;
        }
    }
    if (strict)
        return {};
    // other words between what stood before and after it
    const int most = qMax(4 * len, len + 400);
    for (int reach : {32, 20, 12}) {
        const QString tail = a.before.right(reach), head = a.after.left(reach);
        if (tail.isEmpty() && head.isEmpty())
            break;
        QList<int> lefts, rights;
        if (tail.isEmpty())
            lefts << 0;
        else
            for (int i : occurrences(text, tail))
                lefts << i + int(tail.size());
        if (head.isEmpty())
            rights << n;
        else
            rights = occurrences(text, head);
        Place best;
        qint64 cost = -1;
        for (int l : lefts) {
            const auto r = std::lower_bound(rights.cbegin(), rights.cend(), l);
            if (r == rights.cend() || *r - l > most)
                continue;
            const qint64 c = qAbs(qint64(*r - l) - len) * 50 + qAbs(l - a.start);
            if (cost < 0 || c < cost) {
                cost = c;
                best = {*r > l ? Place::Changed : Place::Gone, l, *r};
            }
        }
        if (cost >= 0)
            return best;
    }
    if (likely)
        return weak;
    // parts of it in the same order (a long passage that was rewritten in the middle and at an edge)
    if (len >= 24) {
        constexpr int kPiece = 12;
        const int stride = qMax(6, len / 300);
        struct Hit {
            int at, off;
        };
        QList<Hit> hits;
        int pieces = 0;
        for (int off = 0; off + kPiece <= len; off += stride, ++pieces)
            for (int i : occurrences(text, a.passage.mid(off, kPiece), 20))
                hits << Hit{i, off};
        std::sort(hits.begin(), hits.end(), [](const Hit &x, const Hit &y) { return x.at < y.at; });
        const int window = len + len / 2 + 40;
        int bestFrom = -1, bestTo = -1, bestCount = 0;
        for (int i = 0, j = 0; i < hits.size(); ++i) {
            j = qMax(j, i);
            while (j + 1 < hits.size() && hits[j + 1].at - hits[i].at <= window)
                ++j;
            QSet<int> different;
            for (int k = i; k <= j; ++k)
                different.insert(hits[k].off);
            if (different.size() > bestCount
                || (different.size() == bestCount && bestFrom >= 0 && qAbs(hits[i].at - a.start) < qAbs(hits[bestFrom].at - a.start))) {
                bestCount = int(different.size());
                bestFrom = i;
                bestTo = j;
            }
        }
        if (bestCount >= 3 && bestCount * 100 >= pieces * (len < 200 ? 50 : 30)) { // (a few common words are not the passage)
            Place p{Place::Changed, hits[bestFrom].at, hits[bestTo].at + kPiece};
            // its edges: what stood before and after it, when that is near, else whole words
            const QString tail = a.before.right(10), head = a.after.left(10);
            const int l = tail.isEmpty() ? -1 : int(text.lastIndexOf(tail, p.start));
            if (l >= 0 && p.start - (l + int(tail.size())) <= hits[bestFrom].off + 60 && l + tail.size() <= p.start)
                p.start = l + int(tail.size());
            else
                while (p.start > 0 && text.at(p.start - 1).isLetterOrNumber())
                    --p.start;
            const int r = head.isEmpty() ? -1 : int(text.indexOf(head, p.end));
            if (r >= 0 && r - p.end <= len - hits[bestTo].off + 60)
                p.end = r;
            else
                while (p.end < n && text.at(p.end).isLetterOrNumber())
                    ++p.end;
            return p;
        }
    }
    if (weak.start >= 0)
        return weak;
    // not there any more: about where it stood
    for (int reach : {24, 14}) {
        if (a.before.size() >= reach)
            if (const int i = nearest(occurrences(text, a.before.right(reach)), a.start - reach); i >= 0)
                return {Place::Gone, i + reach, i + reach};
        if (a.after.size() >= reach)
            if (const int i = nearest(occurrences(text, a.after.left(reach)), a.end); i >= 0)
                return {Place::Gone, i, i};
    }
    return {};
}

// ---------------------------------------------------------------- one mark

QByteArray Mark::toJson() const
{
    QJsonObject o = other;
    o.insert(QStringLiteral("format"), kFormat);
    if (!o.contains(QStringLiteral("version")))
        o.insert(QStringLiteral("version"), 1);
    o.insert(QStringLiteral("id"), id);
    o.insert(QStringLiteral("kind"), kindKey(kind));
    o.insert(QStringLiteral("document"), document);
    o.insert(QStringLiteral("created"), stamp(created));
    o.insert(QStringLiteral("original"), original);
    auto put = [&o](const char *key, const QJsonValue &v, bool is) {
        if (is)
            o.insert(QLatin1String(key), v);
        else
            o.remove(QLatin1String(key));
    };
    put("note", note, !note.isEmpty());
    put("ink", ink, !ink.isEmpty());
    put("title", true, title);
    put("done", stamp(doneAt), done);
    if (!title) {
        o.insert(QStringLiteral("passage"), at.passage);
        o.insert(QStringLiteral("before"), at.before);
        o.insert(QStringLiteral("after"), at.after);
        o.insert(QStringLiteral("start"), at.start);
        o.insert(QStringLiteral("end"), at.end);
    }
    return QJsonDocument(o).toJson(QJsonDocument::Indented);
}

std::optional<Mark> Mark::fromJson(const QByteArray &json)
{
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    if (o.value(QStringLiteral("format")).toString() != kFormat)
        return std::nullopt;
    Mark m;
    m.id = o.value(QStringLiteral("id")).toString();
    const QString kind = o.value(QStringLiteral("kind")).toString();
    m.kind = kindFromKey(kind);
    m.note = o.value(QStringLiteral("note")).toString();
    m.ink = o.value(QStringLiteral("ink")).toObject();
    m.document = o.value(QStringLiteral("document")).toString();
    m.title = o.value(QStringLiteral("title")).toBool();
    m.at.passage = o.value(QStringLiteral("passage")).toString();
    m.at.before = o.value(QStringLiteral("before")).toString();
    m.at.after = o.value(QStringLiteral("after")).toString();
    m.at.start = qMax(0, o.value(QStringLiteral("start")).toInt());
    m.at.end = qMax(m.at.start, o.value(QStringLiteral("end")).toInt());
    m.original = o.value(QStringLiteral("original")).toString();
    m.created = timeOf(o.value(QStringLiteral("created")));
    m.done = o.contains(QStringLiteral("done"));
    m.doneAt = timeOf(o.value(QStringLiteral("done")));
    m.other = o;
    for (const char *key : {"format", "id", "kind", "note", "ink", "document", "title", "passage", "before", "after", "start", "end",
                            "original", "created", "done"})
        m.other.remove(QLatin1String(key));
    return m;
}

// ---------------------------------------------------------------- the marks of a project

QString Marks::folderOf(const QString &projectFolder) { return projectFolder + QLatin1String("/tooldata/revision"); }

bool Marks::anyIn(const QString &projectFolder)
{
    return !QDir(folderOf(projectFolder)).entryList({QStringLiteral("*.json")}, QDir::Files | QDir::NoSymLinks).isEmpty();
}

QString Marks::pathOf(const QString &id) const { return folderOf(m_project->folderPath()) + QLatin1Char('/') + id + QLatin1String(".json"); }

Marks::Marks(Project *project) : QObject(project), m_project(project)
{
    m_writeTimer.setSingleShot(true);
    m_writeTimer.setInterval(15000);
    connect(&m_writeTimer, &QTimer::timeout, this, [this] { flush(); });
    m_lookTimer.setSingleShot(true);
    m_lookTimer.setInterval(1500);
    connect(&m_lookTimer, &QTimer::timeout, this, [this] {
        // (a passage that has just gone may stand in a text that was made before it went: Split does it in that order)
        const QSet<QString> in = m_newlyGone ? m_lookIn + m_local : m_lookIn;
        m_lookIn.clear();
        m_newlyGone = false;
        lookIn(in);
    });
    m_everywhereTimer.setSingleShot(true);
    m_everywhereTimer.setInterval(20);
    connect(&m_everywhereTimer, &QTimer::timeout, this, [this] {
        if (m_everywhere.isEmpty())
            return;
        lookIn({m_everywhere.takeFirst()});
        if (!m_everywhere.isEmpty() && std::any_of(m_marks.cbegin(), m_marks.cend(), [this](const Mark &m) { return isHomeless(m); }))
            m_everywhereTimer.start();
        else
            m_everywhere.clear();
    });
    m_movedTimer.setSingleShot(true);
    m_movedTimer.setInterval(30);
    connect(&m_movedTimer, &QTimer::timeout, this, [this] {
        const QSet<QString> told = m_toldMoved;
        m_toldMoved.clear();
        for (const QString &d : told)
            emit moved(d);
    });

    DocumentStore *docs = project->docs();
    connect(docs, &DocumentStore::textLoaded, this, &Marks::onLoaded);
    connect(docs, &DocumentStore::textEdited, this, &Marks::onEdited);
    connect(docs, &DocumentStore::contentSet, this, [this](const QString &id) {
        locate(id);
        onEdited(id);
    });
    connect(docs, &DocumentStore::aboutToReload, this, [this](const QString &id, bool notes) {
        auto l = m_live.find(id);
        if (notes || l == m_live.end() || !l->doc)
            return;
        // (the words around the marks as they are now: with them the places are found in the new text)
        const QString text = l->doc->toPlainText();
        for (Mark &m : m_marks)
            if (m.document == id && !m.title && !m.gone)
                m.at = anchorNow(m, text);
        l->paused = true;
    });
    connect(docs, &DocumentStore::reloaded, this, [this](const QString &id, bool notes) {
        auto l = m_live.find(id);
        if (notes || l == m_live.end())
            return;
        l->paused = false;
        locate(id);
    });
    connect(docs, &DocumentStore::aboutToDeleteDocument, this, [this](QTextDocument *doc) {
        for (auto l = m_live.begin(); l != m_live.end(); ++l)
            if (l->doc == doc) {
                const QString text = doc->toPlainText();
                for (Mark &m : m_marks)
                    if (m.document == l.key() && !m.title && !m.gone && m_extra.value(m.id).touched)
                        m.at = anchorNow(m, text);
                disconnect(l->changes);
                disconnect(l->changed);
                m_live.erase(l);
                return;
            }
    });
    // (a document thrown away or merged into another one: its marks are looked for where text arrived)
    auto again = [this] {
        if (!m_marks.isEmpty())
            QTimer::singleShot(0, this, [this] {
                m_newlyGone = true;
                m_lookTimer.start();
                emit changed();
            });
    };
    connect(project->model(), &QAbstractItemModel::rowsMoved, this, again);
    connect(project->model(), &QAbstractItemModel::rowsRemoved, this, again);
    connect(project->model(), &QAbstractItemModel::rowsInserted, this, again);
    connect(project->model(), &QAbstractItemModel::modelReset, this, again);
    load(false);
}

Marks::~Marks() = default;

QList<Mark> Marks::all() const { return m_marks.values(); }

const Mark *Marks::mark(const QString &id) const
{
    auto it = m_marks.constFind(id);
    return it == m_marks.constEnd() ? nullptr : &*it;
}

int Marks::openCount() const
{
    return int(std::count_if(m_marks.cbegin(), m_marks.cend(), [](const Mark &m) { return !m.done; }));
}

Marks::Home Marks::homeOf(const Mark &m) const
{
    const BinderItem *it = m_project->item(m.document);
    if (!it)
        return Home::Nowhere;
    if (m_project->isInTrash(it))
        return Home::Trash;
    return m_project->isInDraft(it) ? Home::Draft : Home::Elsewhere;
}

QStringList Marks::inOrder() const
{
    QHash<QString, int> row;
    if (!m_marks.isEmpty()) {
        int n = 0;
        auto take = [&](BinderItem *from) {
            if (from)
                from->forEach([&](const BinderItem *i) { row.insert(i->id, n++); });
        };
        take(m_project->draft());
        if (m_project->root())
            for (BinderItem *i : m_project->root()->children)
                if (i != m_project->draft() && i != m_project->trash())
                    take(i);
        take(m_project->trash());
    }
    struct Key {
        int row;
        bool text;
        int start;
        QDateTime created;
        QString id;
    };
    QList<Key> keys;
    for (const Mark &m : m_marks)
        keys << Key{row.value(m.document, std::numeric_limits<int>::max()), !m.title, m.at.start, m.created, m.id};
    std::sort(keys.begin(), keys.end(), [](const Key &a, const Key &b) {
        return std::tie(a.row, a.text, a.start, a.created, a.id) < std::tie(b.row, b.text, b.start, b.created, b.id);
    });
    QStringList out;
    for (const Key &k : keys)
        out << k.id;
    return out;
}

QString Marks::whyNot() const
{
    const collab::Follower *f = m_project->follower();
    if (!f || !f->isFixedReadOnly()) // (a state that passes: what is done now is kept and sent later)
        return {};
    const QString why = f->whyNotChangeable(QStringLiteral("object:revision"));
    return why.isEmpty() ? tr("this device may only read the project") : why;
}

// ---------------------------------------------------------------- files

bool Marks::isShared() const { return collab::gate().active() && collab::gate().followerOfFolder(m_project->folderPath()); }

// What the folder shows for a mark: false when it is what was known already, or a state that this window wrote itself
bool Marks::isNews(Extra &x, const QByteArray &inFolder)
{
    if (const qsizetype n = x.sent.indexOf(inFolder); n >= 0) {
        x.folder = inFolder;
        x.sent.remove(0, n + 1);
        return false;
    }
    return inFolder != x.folder;
}

void Marks::forget(const QString &id)
{
    m_removed.insert(id, m_extra.take(id));
    m_marks.remove(id);
    m_unwritten.remove(id);
}

void Marks::load(bool again, const QStringList &names)
{
    const QDir dir(folderOf(m_project->folderPath()));
    QSet<QString> there;
    if (names.isEmpty())
        m_unreadable.clear();
    for (const QString &n : names)
        m_unreadable.removeAll(n);
    bool different = false;
    for (const QFileInfo &fi : dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files | QDir::NoSymLinks)) {
        if (!names.isEmpty() && !names.contains(fi.fileName()))
            continue;
        const QString id = fi.completeBaseName();
        QByteArray data;
        if (fi.size() > kLargestFile || !vault::readFile(fi.filePath(), &data)) {
            m_unreadable << fi.fileName();
            there.insert(id);
            continue;
        }
        there.insert(id);
        if (again && m_marks.contains(id) && !isNews(m_extra[id], data))
            continue;
        if (m_unremoved.contains(id))
            continue; // (removed here, the file could not be removed yet)
        if (auto r = m_removed.find(id); r != m_removed.end() && !isNews(*r, data))
            continue; // (removed here, and the folder does not know it yet)
        std::optional<Mark> m = Mark::fromJson(data);
        if (!m) {
            m_unreadable << fi.fileName();
            continue;
        }
        m->id = id; // (the file's name counts)
        m_marks.insert(id, *m);
        Extra x;
        x.written = x.folder = data;
        m_extra.insert(id, x);
        m_removed.remove(id);
        m_unwritten.remove(id);
        different = true;
    }
    if (again) {
        const QStringList have = m_marks.keys();
        for (const QString &id : have)
            if (!there.contains(id) && !m_unwritten.contains(id) && (names.isEmpty() || names.contains(id + QLatin1String(".json")))
                && isNews(m_extra[id], {})) {
                m_marks.remove(id);
                m_extra.remove(id);
                different = true;
            }
        for (auto r = m_removed.begin(); r != m_removed.end(); ++r)
            if (!there.contains(r.key()) && (names.isEmpty() || names.contains(r.key() + QLatin1String(".json"))))
                isNews(*r, {});
    }
    if (!different)
        return;
    QSet<QString> documents;
    for (const Mark &m : std::as_const(m_marks))
        documents.insert(m.document);
    for (const QString &d : std::as_const(documents)) {
        follow(d);
        locate(d);
    }
    if (again)
        emit changed();
}

void Marks::readAgain(const QStringList &names) { load(true, names); }

bool Marks::write(const QString &id, QString *error)
{
    auto it = m_marks.constFind(id);
    if (it == m_marks.constEnd())
        return true;
    Extra &x = m_extra[id];
    const QByteArray data = it->toJson();
    QString why;
    if (data != x.written) {
        const QString path = pathOf(id);
        QDir().mkpath(QFileInfo(path).absolutePath());
        if (!safesave::writeFile(path, data, &why)) {
            m_unwritten.insert(id);
            noteFailure(why);
            if (error)
                *error = why;
            return false;
        }
        x.written = data;
        if (isShared())
            x.sent << data;
        else
            x.folder = data;
    }
    x.touched = false;
    m_unwritten.remove(id);
    return true;
}

bool Marks::removeFile(const QString &id, QString *error)
{
    const QString path = pathOf(id);
    const bool shared = isShared(); // (then the file can be on its way to the folder still: the host is always told)
    if ((!shared && !QFileInfo::exists(path)) || safesave::removeFile(path)) {
        if (auto r = m_removed.find(id); r != m_removed.end()) {
            if (shared)
                r->sent << QByteArray();
            else
                r->folder.clear();
        }
        m_unremoved.remove(id);
        return true;
    }
    m_unremoved.insert(id);
    const QString why = tr("%1 could not be removed.").arg(QDir::toNativeSeparators(path));
    noteFailure(why);
    if (error)
        *error = why;
    return false;
}

void Marks::noteFailure(const QString &error)
{
    m_project->setUnsavedExtra(kUnsavedKey, tr("Revision marks"), true);
    if (!m_writeTimer.isActive())
        m_writeTimer.start();
    if (!m_toldFailure) {
        m_toldFailure = true;
        emit failed(error);
    }
}

bool Marks::flush(QString *error)
{
    m_writeTimer.stop();
    bool ok = true;
    QHash<QString, QString> texts;
    const QStringList ids = m_marks.keys();
    for (const QString &id : ids) {
        Mark &m = m_marks[id];
        Extra &x = m_extra[id];
        if (!m_unwritten.contains(id)) {
            if (!x.touched || m.title)
                continue;
            const std::optional<Mark> file = Mark::fromJson(x.written);
            if (!m_local.contains(m.document) && !(file && m_local.contains(file->document)))
                continue; // (the text came from another device: that one writes)
            auto l = m_live.constFind(m.document);
            if (l != m_live.constEnd() && l->doc) {
                if (!texts.contains(m.document))
                    texts.insert(m.document, l->doc->toPlainText());
                const QString &text = texts[m.document];
                if (!m.gone)
                    m.at = anchorNow(m, text);
                // does the file lead to the right place as it is?
                if (file && file->document == m.document && file->at.passage == m.at.passage) {
                    const Place p = find(text, file->at);
                    if (m.gone ? p.how == Place::Gone : (p.how == Place::Exact && p.start == m.at.start)) {
                        x.touched = false;
                        continue;
                    }
                }
            }
        }
        ok = write(id, error) && ok;
    }
    const QSet<QString> gone = m_unremoved;
    for (const QString &id : gone)
        ok = removeFile(id, error) && ok;
    if (m_unwritten.isEmpty() && m_unremoved.isEmpty() && ok) {
        m_toldFailure = false;
        m_project->setUnsavedExtra(kUnsavedKey, QString(), false);
    }
    return ok;
}

void Marks::writeUnsaved(const QString &dir, CopyTally *tally) const
{
    for (const Mark &m : m_marks) {
        if (!m_unwritten.contains(m.id) && !m_extra.value(m.id).touched)
            continue;
        Mark now = m;
        if (auto l = m_live.constFind(m.document); !m.title && !m.gone && l != m_live.constEnd() && l->doc)
            now.at = anchorNow(m, l->doc->toPlainText());
        const QString rel = QStringLiteral("tooldata/revision/%1.json").arg(m.id), target = QDir(dir).filePath(rel);
        QDir().mkpath(QFileInfo(target).absolutePath());
        QString why;
        tally->add(rel, safesave::writeFile(target, now.toJson(), &why), why);
    }
}

// ---------------------------------------------------------------- staying at the passage

Anchor Marks::anchorNow(const Mark &m, const QString &text) const { return anchorAt(text, m.at.start, m.at.end); }

void Marks::follow(const QString &document)
{
    if (m_live.contains(document))
        return;
    QTextDocument *doc = m_project->docs()->loadedText(document);
    if (!doc)
        return;
    Live l;
    l.doc = doc;
    l.characters = doc->characterCount();
    l.changes = connect(doc, &QTextDocument::contentsChange, this,
                        [this, document](int pos, int removed, int added) { onChange(document, pos, removed, added); });
    // Qt tells where a text changed only when the text has a layout, that is, when an editor showed it. A command that changes a
    // text that no editor has shown yet is seen here
    l.changed = connect(doc, &QTextDocument::contentsChanged, this, [this, document] {
        auto at = m_live.find(document);
        if (at == m_live.end() || at->paused || !at->doc)
            return;
        if (at->told) {
            at->told = false;
            return;
        }
        locate(document);
        const QString text = at->doc->toPlainText();
        for (Mark &m : m_marks)
            if (m.document == document && !m.title && !m.gone)
                m.at = anchorNow(m, text);
        if (m_local.contains(document))
            onEdited(document);
    });
    m_live.insert(document, l);
}

void Marks::onLoaded(const QString &document)
{
    if (std::none_of(m_marks.cbegin(), m_marks.cend(), [&](const Mark &m) { return m.document == document; }))
        return;
    follow(document);
    locate(document);
}

void Marks::locate(const QString &document)
{
    auto l = m_live.constFind(document);
    if (l == m_live.constEnd() || !l->doc)
        return;
    m_live[document].characters = l->doc->characterCount();
    const QString text = l->doc->toPlainText();
    bool any = false;
    for (Mark &m : m_marks)
        if (m.document == document && !m.title)
            any = locate(m, text) || any;
    if (any)
        tellMoved(document);
}

bool Marks::locate(Mark &m, const QString &text)
{
    const Anchor was = m.at;
    const bool gone = m.gone;
    if (m.at.start < m.at.end && QStringView(text).mid(m.at.start, m.at.end - m.at.start) == m.at.passage
        && around(text, m.at.start, m.at.end, m.at) >= qMin(24, int(m.at.before.size() + m.at.after.size()))) {
        m.gone = false;
        return gone;
    }
    Place p = find(text, m.at);
    if (p.how != Place::Exact && m.original != m.at.passage && !m.original.isEmpty()) {
        // (an older version of the text was restored: the words as they were when the mark was made)
        Anchor first = m.at;
        first.passage = m.original;
        if (const Place q = find(text, first, true); q.how == Place::Exact)
            p = q;
    }
    m.gone = p.how == Place::Gone;
    m_newlyGone = m_newlyGone || (m.gone && !gone);
    if (m.gone) {
        m.at.start = m.at.end = p.start;
    } else {
        m.at.start = p.start;
        m.at.end = qMin(p.end, p.start + kLongestPassage);
        m.at.passage = text.mid(m.at.start, m.at.end - m.at.start);
    }
    Extra &x = m_extra[m.id];
    x.retype = false;
    x.touched = true;
    return m.gone != gone || m.at.start != was.start || m.at.end != was.end || m.at.passage != was.passage;
}

void Marks::onEdited(const QString &document)
{
    m_local.insert(document);
    if (m_marks.isEmpty())
        return;
    if (!m_writeTimer.isActive()
        && std::any_of(m_marks.cbegin(), m_marks.cend(), [&](const Mark &m) { return m.document == document && m_extra.value(m.id).touched; }))
        m_writeTimer.start();
    if (std::any_of(m_marks.cbegin(), m_marks.cend(), [this](const Mark &m) { return isHomeless(m); })) {
        m_lookIn.insert(document);
        m_lookTimer.start();
    }
}

void Marks::onChange(const QString &document, int pos, int removed, int added)
{
    auto l = m_live.find(document);
    if (l == m_live.end() || !l->doc || l->paused)
        return;
    l->told = true;
    const QTextDocument *doc = l->doc;
    // A text that gets its layout (an editor shows it for the first time) says that all of it was added, but nothing has changed
    const int before = l->characters;
    l->characters = doc->characterCount();
    if (pos == 0 && removed == 0 && added >= l->characters && before == l->characters)
        return;
    // (a change of the whole text counts the end of the last paragraph too)
    if (const int over = pos + added - (doc->characterCount() - 1); over > 0) {
        added = qMax(0, added - over);
        removed = qMax(0, removed - over);
    }
    if (!removed && !added)
        return;
    const int pe = pos + removed, d = added - removed;
    bool any = false;
    for (Mark &m : m_marks) {
        if (m.document != document || m.title)
            continue;
        Extra &x = m_extra[m.id];
        int s = m.at.start, e = m.at.end;
        auto take = [&](int from, int to) { // the passage is what stands there now
            m.at.start = from;
            m.at.end = qMin(to, from + kLongestPassage);
            m.at.passage = piece(doc, m.at.start, m.at.end);
            m.gone = false;
            x.touched = any = true;
            if (m.at.passage == x.lost) { // (taken back)
                x.retype = false;
                x.lost.clear();
            }
        };
        auto lose = [&](int at, bool typing) { // its words stay as they were
            if (!x.retype)
                x.lost = m.at.passage;
            x.retype = typing;
            m.at.start = m.at.end = at;
            m.gone = true;
            x.touched = any = m_newlyGone = true;
        };
        if (m.gone) {
            if (s < 0)
                continue;
            const bool here = pos <= s && pe >= s;
            // taken back: the words are there again (with Undo, or pasted at another place of the document)
            bool back = false;
            const int from = qMax(0, pos - kContext);
            QString now;
            for (const QString &words : {x.lost, m.at.passage, m.original}) {
                if (words.isEmpty() || added < words.size())
                    continue;
                if (now.isEmpty())
                    now = piece(doc, from, pos + added + kContext);
                int best = -1, points = -1;
                for (int i : occurrences(now, words, 50)) {
                    if (from + i < pos || from + i + words.size() > pos + added)
                        continue;
                    if (const int n = around(now, i, i + int(words.size()), m.at); n > points) {
                        best = i;
                        points = n;
                    }
                }
                if (best < 0 || !(here || points >= 16 || words.size() >= 30))
                    continue;
                x.retype = false;
                x.lost.clear();
                take(from + best, from + best + int(words.size()));
                back = true;
                break;
            }
            if (back)
                continue;
            if (here && x.retype && added > 0 && removed == 0 && !piece(doc, pos, pos + added).contains(QLatin1Char('\n'))) {
                take(s, s + added);
                continue;
            }
            x.retype = x.retype && here;
            m.at.start = m.at.end = pe <= s && pos != s ? s + d : qMin(s, pos);
            x.touched = true;
            continue;
        }
        if (removed == added && pos < e && pe > s && piece(doc, s, e) == m.at.passage)
            continue; // the look only, or other words around it
        if (pos >= e) {
            const bool goesOn = pos == e && removed == 0 && x.retype && !piece(doc, pos, pos + added).contains(QLatin1Char('\n'));
            if (goesOn)
                take(s, e + added);
            else
                x.retype = false;
            x.touched = x.touched || pos < e + kContext;
        } else if (pe <= s) {
            m.at.start = s + d;
            m.at.end = e + d;
            x.retype = false;
            x.touched = any = true;
        } else if (pos >= s && pe <= e) {
            if (pos == s && pe == e) {
                if (!x.retype)
                    x.lost = m.at.passage;
                x.retype = true;
            }
            if (e + d > s)
                take(s, e + d);
            else
                lose(s, true);
        } else {
            // the change goes beyond the passage
            if (added > 40) {
                // (several places changed in one step, as Replace All does, come as one change from the first to the last)
                const int from = qMax(0, qMin(pos, s) - 2 * kContext);
                const int to = qMin(doc->characterCount() - 1, qMax(pos + added, e + d) + 2 * kContext);
                Anchor a = m.at;
                a.start -= from;
                a.end -= from;
                const Place p = find(piece(doc, from, to), a);
                if (p.how != Place::Gone) {
                    take(from + p.start, from + p.end);
                    x.retype = false;
                    continue;
                }
            }
            if (pos <= s && pe >= e) {
                if (added > 0 && added <= 12 && !piece(doc, pos, pos + added).contains(QLatin1Char('\n'))) {
                    // (typed over a selection that is larger than the passage; a whole text put in its place is something else)
                    x.lost = m.at.passage;
                    x.retype = true;
                    take(pos, pos + added);
                } else {
                    lose(pos, added == 0);
                }
            } else if (pos < s) {
                take(pos + added, e + d);
            } else {
                take(s, pos);
            }
        }
    }
    if (any)
        tellMoved(document);
}

void Marks::tellMoved(const QString &document)
{
    m_toldMoved.insert(document);
    if (!m_movedTimer.isActive())
        m_movedTimer.start();
}

bool Marks::isHomeless(const Mark &m) const
{
    if (m.title)
        return false;
    const Home h = homeOf(m);
    return m.gone || h == Home::Trash || h == Home::Nowhere;
}

void Marks::lookIn(const QSet<QString> &documents)
{
    bool any = false;
    QHash<QString, QString> texts;
    for (Mark &m : m_marks) {
        if (!isHomeless(m))
            continue;
        const Extra x = m_extra.value(m.id);
        if (x.retype)
            continue; // (it is being rewritten at its place)
        Anchor a = m.at;
        if (!x.lost.isEmpty())
            a.passage = x.lost;
        for (const QString &d : documents) {
            const BinderItem *it = m_project->item(d);
            if (!it || !it->hasText() || (d != m.document && m_project->isInTrash(it)) || (d == m.document && !m.gone))
                continue;
            if (!texts.contains(d)) {
                const QTextDocument *doc = m_project->docs()->loadedText(d);
                texts.insert(d, doc ? doc->toPlainText() : m_project->docs()->plainText(d));
            }
            const Place p = find(texts[d], a, true);
            if (p.how != Place::Exact)
                continue;
            m.document = d;
            m.gone = false;
            m.at = anchorAt(texts[d], p.start, p.end);
            m_extra[m.id].touched = true;
            m_extra[m.id].lost.clear();
            follow(d);
            if (m_local.contains(d) && !m_writeTimer.isActive())
                m_writeTimer.start();
            any = true;
            break;
        }
    }
    if (any)
        emit changed();
}

void Marks::lookEverywhere()
{
    if (!m_everywhere.isEmpty() || std::none_of(m_marks.cbegin(), m_marks.cend(), [this](const Mark &m) { return isHomeless(m); }))
        return;
    for (const BinderItem *i : m_project->allItems())
        if (i->hasText() && i->charCount > 0 && !m_project->isInTrash(i))
            m_everywhere << i->id;
    if (!m_everywhere.isEmpty())
        m_everywhereTimer.start();
}

// ---------------------------------------------------------------- changes that can be taken back

void Marks::push(const Step &s)
{
    m_undo << s;
    while (m_undo.size() > kMostSteps)
        m_undo.removeFirst();
    m_redo.clear();
}

QStringList Marks::add(const QList<Mark> &marks)
{
    Step s;
    QStringList ids;
    for (Mark m : marks) {
        if (m.document.isEmpty() || (!m.title && m.at.passage.isEmpty()))
            continue;
        m.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        m.created = QDateTime::currentDateTime();
        if (m.original.isEmpty() && !m.title)
            m.original = m.at.passage;
        m_marks.insert(m.id, m);
        m_extra.insert(m.id, {});
        follow(m.document);
        // (the pages can be older than the text)
        if (auto l = m_live.constFind(m.document); !m.title && l != m_live.constEnd() && l->doc) {
            const QString text = l->doc->toPlainText();
            locate(m_marks[m.id], text);
            if (!m_marks[m.id].gone)
                m_marks[m.id].at = anchorNow(m_marks[m.id], text);
        }
        m_extra[m.id].touched = false;
        write(m.id);
        s.marks << Step::One{m.id, std::nullopt, m_marks.value(m.id)};
        ids << m.id;
    }
    if (ids.isEmpty())
        return ids;
    s.what = tr("Mark");
    push(s);
    emit changed();
    return ids;
}

bool Marks::change(const QString &id, const std::function<void(Mark &)> &how, const QString &what)
{
    auto it = m_marks.find(id);
    if (it == m_marks.end())
        return false;
    Step s;
    s.what = what;
    const Mark before = *it;
    how(*it);
    it->id = id;
    if (it->toJson() == before.toJson())
        return false;
    s.marks << Step::One{id, before, *it};
    push(s);
    write(id);
    emit changed();
    return true;
}

bool Marks::setDone(const QString &id, bool done)
{
    return change(
        id,
        [done](Mark &m) {
            if (m.done == done)
                return;
            m.done = done;
            m.doneAt = done ? QDateTime::currentDateTime() : QDateTime();
        },
        done ? tr("Done") : tr("Not Done"));
}

int Marks::remove(const QStringList &ids, const QString &what)
{
    Step s;
    s.what = what.isEmpty() ? tr("Remove Mark") : what;
    for (const QString &id : ids) {
        auto it = m_marks.constFind(id);
        if (it == m_marks.constEnd())
            continue;
        s.marks << Step::One{id, *it, std::nullopt};
        forget(id);
        removeFile(id);
    }
    if (s.marks.isEmpty())
        return 0;
    push(s);
    emit changed();
    return int(s.marks.size());
}

void Marks::apply(const Step &s, bool forward)
{
    for (const Step::One &one : s.marks) {
        const std::optional<Mark> &to = forward ? one.after : one.before;
        auto it = m_marks.find(one.id);
        if (!to) {
            if (it != m_marks.end()) {
                forget(one.id);
                removeFile(one.id);
            }
            continue;
        }
        if (it != m_marks.end()) {
            // only what the writer set: its place is where it is now
            it->kind = to->kind;
            it->note = to->note;
            it->ink = to->ink;
            it->done = to->done;
            it->doneAt = to->doneAt;
        } else {
            m_marks.insert(one.id, *to);
            Extra x = m_removed.take(one.id);
            x.written.clear();
            x.touched = x.retype = false;
            x.lost.clear();
            m_extra.insert(one.id, x);
            m_unremoved.remove(one.id);
            follow(to->document);
            if (auto l = m_live.constFind(to->document); !to->title && l != m_live.constEnd() && l->doc)
                locate(m_marks[one.id], l->doc->toPlainText());
        }
        write(one.id);
    }
    emit changed();
}

void Marks::undo()
{
    if (m_undo.isEmpty())
        return;
    const Step s = m_undo.takeLast();
    m_redo << s;
    apply(s, false);
}

void Marks::redo()
{
    if (m_redo.isEmpty())
        return;
    const Step s = m_redo.takeLast();
    m_undo << s;
    apply(s, true);
}

} // namespace revision
} // namespace qb
