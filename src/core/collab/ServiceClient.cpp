#include "core/collab/ServiceClient.h"

#include "core/ProjectTypes.h"
#include "core/SafeSave.h"
#include "core/collab/Blobs.h"
#include "core/collab/OpApply.h"
#include "core/collab/PathClass.h"
#include "core/collab/StatusModel.h"
#include "core/collab/ServiceProtocol.h"
#include "core/collab/net/MemLink.h"
#include "core/crypto/Vault.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QMetaMethod>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <utility>

namespace qb {
namespace collab {

using net::Frame;

ServiceClient::ServiceClient(net::Link *link, QObject *parent) : QObject(parent), m_link(link)
{
    link->setParent(this);
    link->setOwnProgram();
    m_again.setSingleShot(true);
    m_again.setInterval(5000);
    connect(&m_again, &QTimer::timeout, this, [this] { sendNext(); });
    m_flushSoon.setSingleShot(true);
    m_flushSoon.setInterval(200);
    connect(&m_flushSoon, &QTimer::timeout, this, [this] { m_follower.capture().flush(); });
    m_follower.m_read = [this] { projectRead(); };
    m_readSoon.setSingleShot(true);
    connect(&m_readSoon, &QTimer::timeout, this, &ServiceClient::tellRead);
    m_follower.m_fileRead = [this](const QString &path, const QString &sha) {
        if (QThread::currentThread() != thread()) // (nobody writes on from what another thread reads)
            return;
        m_filesRead.insert(path, sha);
        if (!m_readSoon.isActive())
            m_readSoon.start(0);
    };
    m_follower.m_unsent = [this] { return !m_unsent.isEmpty() || m_follower.capture().hasReady(); };
    m_follower.m_withHost = [this] {
        m_follower.capture().flush();
        return linkAlive() && !m_follower.capture().hasReady() && !busy() && m_pending == 0 && m_state == int(ShareState::UpToDate) && m_ready;
    };
    m_follower.m_writeUnsent = [this](const QString &dir, CopyTally *tally) {
        collect();
        for (const Change &c : std::as_const(m_unsent))
            for (const proto::FileOp &f : c.what.files) {
                if (f.kind != proto::FileOp::Put)
                    continue;
                const QString path = QDir(dir).filePath(f.path);
                QDir().mkpath(QFileInfo(path).absolutePath());
                QString why;
                const bool ok = safesave::writeFile(path, c.what.blobs.value(f.hash), &why);
                if (tally)
                    tally->add(f.path, ok, why);
            }
    };
    connect(link, &net::Link::frameReceived, this, &ServiceClient::onFrame);
    connect(link, &net::Link::closed, this, [this](const QString &) {
        m_gone = true;
        m_follower.setReadOnly(true, tr("the connection to the Live Sync service was lost"), false);
        emit serviceGone();
        emit stateChanged();
    });
}

ServiceClient::~ServiceClient()
{
    if (m_link && m_link->state() != net::Link::State::Closed) {
        // the service's end is told at once (an in-memory link would tell it later, when this end is gone), so that it lets go of
        // this window
        if (auto *mem = qobject_cast<net::MemLink *>(m_link))
            mem->setSynchronous(true);
        m_link->close();
    }
}

bool ServiceClient::linkAlive() const { return !m_gone && m_link && m_link->state() == net::Link::State::Ready; }

QString ServiceClient::nextId() { return QString::number(++m_counter) + QLatin1Char('-') + QUuid::createUuid().toString(QUuid::Id128).left(8); }

void ServiceClient::sendMsg(const QJsonObject &m)
{
    if (m_link)
        m_link->send(Frame::json(m));
}

ServiceClient::Attached ServiceClient::attach(const QString &folder, bool keepHosting, int timeoutMs)
{
    Attached a;
    m_folder = QFileInfo(folder).absoluteFilePath();
    const QString id = nextId();
    sendMsg(local::msg(local::ATTACH, {{"id", id}, {"folder", m_folder}, {"keepHosting", keepHosting}}));
    QElapsedTimer t;
    t.start();
    while (!m_answers.contains(id) && t.elapsed() < timeoutMs && !m_gone) {
        QEventLoop l;
        QTimer::singleShot(10, &l, &QEventLoop::quit);
        l.exec();
    }
    if (!m_answers.contains(id)) {
        a.code = m_gone ? QStringLiteral("LINK") : QStringLiteral("TIMEOUT");
        return a;
    }
    const QJsonObject r = m_answers.take(id);
    a.ok = r.value(QStringLiteral("ok")).toBool();
    a.code = r.value(QStringLiteral("code")).toString();
    a.text = r.value(QStringLiteral("text")).toString();
    if (a.ok) {
        if (m_uuid != r.value(QStringLiteral("uuid")).toString()) { // (not when onFrame took the answer in already: its state may be older than a later one)
            m_uuid = r.value(QStringLiteral("uuid")).toString();
            applyState(r);
        }
        a.uuid = m_uuid;
        a.title = r.value(QStringLiteral("title")).toString();
        a.hostName = m_hostName;
        a.host = m_host;
        a.ready = m_ready;
    }
    return a;
}

void ServiceClient::detach()
{
    if (!m_uuid.isEmpty())
        sendMsg(local::msg(local::DETACH, {{"uuid", m_uuid}}));
    m_uuid.clear();
}

void ServiceClient::applyState(const QJsonObject &m)
{
    m_host = m.value(QStringLiteral("host")).toBool();
    m_hostName = m.value(QStringLiteral("hostName")).toString();
    m_state = m.value(QStringLiteral("state")).toInt();
    m_ready = m.value(QStringLiteral("ready")).toBool();
    m_readOnly = m.value(QStringLiteral("readOnly")).toBool();
    m_readOnlyReason = m.value(QStringLiteral("readOnlyReason")).toString();
    m_pending = m.value(QStringLiteral("pending")).toInt();
    m_drafts = m.value(QStringLiteral("drafts")).toInt();
    m_seq = qint64(m.value(QStringLiteral("seq")).toDouble());
    m_epoch = qint64(m.value(QStringLiteral("epoch")).toDouble());
    m_hostId = m.value(QStringLiteral("hostDeviceId")).toString();
    QHash<QString, QString> held;
    const QJsonObject h = m.value(QStringLiteral("held")).toObject();
    for (auto it = h.constBegin(); it != h.constEnd(); ++it)
        held.insert(it.key(), it.value().toString());
    // the follower's picture of locks of others
    for (auto it = m_held.constBegin(); it != m_held.constEnd(); ++it)
        if (!held.contains(it.key()))
            m_follower.clearHeld(it.key());
    for (auto it = held.constBegin(); it != held.constEnd(); ++it)
        m_follower.setHeldElsewhere(it.key(), it.value());
    m_held = held;
    m_unreachable.clear();
    for (const QJsonValue &v : m.value(QStringLiteral("unreachable")).toArray())
        m_unreachable.insert(v.toString());
    QStringList mine;
    for (const QJsonValue &v : m.value(QStringLiteral("mine")).toArray())
        mine << v.toString();
    m_follower.setMine(mine);
    m_tokens = m.value(QStringLiteral("mineTokens")).toObject();
    m_follower.setReadOnly(m_readOnly, m_readOnlyReason, m.value(QStringLiteral("readOnlyFixed")).toBool());
}

void ServiceClient::onFrame(const Frame &f)
{
    bool ok = false;
    const QJsonObject m = f.kind == Frame::Json ? f.object(&ok) : QJsonObject();
    if (!ok)
        return;
    const QString t = local::typeOf(m);
    const QString uuid = m.value(QStringLiteral("uuid")).toString();
    if (t == QLatin1String(local::SUBMITTED)) {
        onSubmitted(m);
        return;
    }
    if (t == QLatin1String(local::ATTACHED) || t == QLatin1String(local::PONG) || t == QLatin1String(local::JOB_RESULT)) {
        m_answers.insert(m.value(QStringLiteral("re")).toString(), m);
        // The answer to an attach is taken in at once: the service's next messages of the project (a state change right after it)
        // may be read before attach() looks at its answer, and they would be dropped as "not my project" otherwise.
        if (t == QLatin1String(local::ATTACHED) && m.value(QStringLiteral("ok")).toBool() && m_uuid.isEmpty()) {
            m_uuid = m.value(QStringLiteral("uuid")).toString();
            applyState(m);
        }
        return;
    }
    if (t == QLatin1String(local::QUIT)) {
        emit quitRequested();
        return;
    }
    if (uuid != m_uuid)
        return;
    if (t == QLatin1String(local::STATE)) {
        applyState(m);
        emit stateChanged();
    } else if (t == QLatin1String(local::NET)) { // (1.0, card N4) the status icons
        m_net = m;
        emit netChanged();
    } else if (t == QLatin1String(local::EVENT)) {
        m_told = qMax(m_told, qint64(m.value(QStringLiteral("n")).toDouble()));
        onEvent(m);
    } else if (t == QLatin1String(local::LIVE)) { // 0.105.0 (item 250)
        emit liveReceived(m.value(QStringLiteral("live")).toObject());
    } else if (t == QLatin1String(local::MET)) { // (0.111.0)
        for (const char *name : {"kept", "place", "trash"}) {
            QJsonArray l = m_met.value(QLatin1String(name)).toArray();
            for (const QJsonValue &v : m.value(QLatin1String(name)).toArray())
                l.append(v);
            m_met.insert(QLatin1String(name), l);
        }
        emit metOthers();
    } else if (t == QLatin1String(local::ANSWER_LOST)) {
        emit answerLost(m.value(QStringLiteral("question")).toString(), m.value(QStringLiteral("text")).toString());
    } else if (t == QLatin1String(local::REPLACED)) {
        m_told = qMax(m_told, qint64(m.value(QStringLiteral("n")).toDouble()));
        collect();
        forget(m.value(QStringLiteral("with")).toArray()); // (they are in the project that the window opens now)
        m_replaced = true;
        emit replicaReplaced();
    } else if (t == QLatin1String(local::ENDED)) {
        emit sharingEnded();
    } else if (t == QLatin1String(local::RESULT)) {
        const QString opId = m.value(QStringLiteral("opId")).toString();
        const QString kind = m.value(QStringLiteral("kind")).toString();
        if (kind == QLatin1String("notRemoved")) {
            QStringList items;
            for (const QJsonValue &v : m.value(QStringLiteral("items")).toArray())
                items << v.toString();
            if (m.value(QStringLiteral("over")).toBool() && m_open.removeAll(opId) == 0 && !m_sentId.isEmpty())
                m_earlyResults.insert(opId, Outcome::Commit);
            keepItems(opId, items);
            return;
        }
        if (kind == QLatin1String("divided")) {
            OpList ops;
            for (const QJsonValue &v : m.value(QStringLiteral("ops")).toArray())
                if (Op op; proto::fromJson(v.toObject(), &op))
                    ops << op;
            divided(opId, m.value(QStringLiteral("other")).toString(), ops);
            return;
        }
        if (kind == QLatin1String("settled")) { // (what it became was told before)
            if (m_earlyResults.contains(opId))
                m_earlyResults.insert(opId, Outcome::NoCommit);
            setOutcome(opId, Outcome::NoCommit);
            return;
        }
        const bool none = kind == QLatin1String("rejected") || kind == QLatin1String("draft");
        const Outcome end = none ? Outcome::NoCommit : kind == QLatin1String("aside") ? Outcome::Aside : Outcome::Commit;
        if (kind != QLatin1String("problem") && m_open.removeAll(opId) == 0 && !m_sentId.isEmpty())
            m_earlyResults.insert(opId, qMax(end, m_earlyResults.value(opId)));
        setOutcome(opId, end);
        if (kind == QLatin1String("committed"))
            emit committed(opId, qint64(m.value(QStringLiteral("seq")).toDouble()));
        else if (kind == QLatin1String("rejected"))
            emit rejected(opId, m.value(QStringLiteral("rejects")).toArray());
        else if (kind == QLatin1String("draft"))
            emit draftKept(opId, m.value(QStringLiteral("reason")).toString());
        else if (kind == QLatin1String("problem"))
            emit problem(opId, m.value(QStringLiteral("code")).toString());
    } else if (t == QLatin1String(local::LOCK_EVT)) {
        const QString kind = m.value(QStringLiteral("kind")).toString();
        const QString r = m.value(QStringLiteral("resource")).toString();
        if (kind == QLatin1String("granted"))
            emit lockGranted(r);
        else if (kind == QLatin1String("denied"))
            emit lockDenied(r, m.value(QStringLiteral("holder")).toString(), m.value(QStringLiteral("reason")).toString());
        else if (kind == QLatin1String("revoked"))
            emit lockRevoked(r, m.value(QStringLiteral("reason")).toString());
    } else if (t == QLatin1String(local::EDIT_EVT)) {
        const QString kind = m.value(QStringLiteral("kind")).toString();
        const QString r = m.value(QStringLiteral("resource")).toString();
        if (kind == QLatin1String("asked"))
            emit editAsked(r, m.value(QStringLiteral("asker")).toString(), qint64(m.value(QStringLiteral("waitMs")).toDouble()));
        else
            emit editStatus(r, m.value(QStringLiteral("declined")).toBool(), qint64(m.value(QStringLiteral("waitMs")).toDouble()),
                            m.value(QStringLiteral("mayForce")).toBool(), m.value(QStringLiteral("holder")).toString());
    }
}

// A change that is set aside stays among those this window counts as its own on top of what it knows: it is still what the window shows.
// (Before, what was deleted next seemed never to have been there: a part of an emptied Trash came back.)
void ServiceClient::setOutcome(const QString &opId, Outcome o)
{
    if (o != Outcome::Aside && o != Outcome::NoCommit)
        return;
    m_wrote.remove(opId); // (it does not become a commit)
    if (o == Outcome::Aside)
        return;
    for (qsizetype i = m_taken.size() - 1; i >= 0; --i)
        if (m_taken.at(i).opId == opId) {
            if (i > 0)
                m_taken[i - 1].after << m_taken.at(i).after; // (it stands above that one, too)
            m_taken.removeAt(i);
        }
}

// ---------------------------------------------------------------- what the window changed

void ServiceClient::follow()
{
    Capture &cap = m_follower.capture();
    cap.setListener([this] { QMetaObject::invokeMethod(this, [this] { sendCaptured(); }, Qt::QueuedConnection); });
    cap.setOpenListener([this] {
        QMetaObject::invokeMethod(this, [this] {
            if (!m_flushSoon.isActive())
                m_flushSoon.start();
        }, Qt::QueuedConnection);
    });
}

void ServiceClient::stopFollowing()
{
    m_follower.capture().setListener(nullptr);
    m_follower.capture().setOpenListener(nullptr);
    m_flushSoon.stop();
}

void ServiceClient::putFiles(const QList<QPair<QString, QByteArray>> &files)
{
    QList<FileChange> l;
    for (const auto &f : files) {
        FileChange c;
        c.path = f.first;
        c.data = f.second;
        c.sha256 = sha256Hex(f.second).toLatin1();
        c.info = classify(f.first);
        if (!c.info.capturable() || c.info.hostOnly())
            continue;
        m_putHere.insert(c.path);
        l << c;
    }
    if (l.isEmpty())
        return;
    m_follower.capture().add(l);
    m_follower.capture().flush();
}

// The window reads the project (Project::open): all that was told before is in what it reads. (Else a window that came while the copy was
// still being made took in no commit at all, and what was written in it counted as written on the state before.)
void ServiceClient::projectRead()
{
    m_indexKnown = false;
    m_indexOps.clear();
    m_missed.clear();
    m_waiting.clear();
    m_replaced = false;
    m_seen = m_told;
    if (!m_uuid.isEmpty())
        sendMsg(local::msg(local::SEEN, {{"uuid", m_uuid}, {"seen", double(m_unsent.isEmpty() ? m_seen : qMin(m_seen, m_unsent.first().seen))}}));
}

QByteArray ServiceClient::knownIndex()
{
    if (!m_indexKnown) {
        m_index = m_follower.indexRead();
        m_indexKnown = true;
    }
    if (!m_index.isEmpty() && !m_indexOps.isEmpty()) {
        // (what does not fit is there already: a commit that was in the folder when the project was opened is told once more)
        OpList there;
        applyToIndex(&m_index, m_indexOps, nullptr, &there);
        m_indexOps.clear();
    }
    return m_index;
}

bool ServiceClient::indexOnItsWay() const
{
    return std::any_of(m_taken.begin(), m_taken.end(), [](const Taken &t) { return !t.ops.isEmpty(); }) || std::any_of(m_unsent.begin(), m_unsent.end(), [](const Change &c) { return !c.what.ops.isEmpty(); });
}

bool ServiceClient::isRemoving() const
{
    const auto removes = [](const OpList &ops) {
        return std::any_of(ops.begin(), ops.end(), [](const Op &op) { return op.kind == Op::ItemDelete || op.kind == Op::ItemTrash; });
    };
    return std::any_of(m_taken.begin(), m_taken.end(), [&](const Taken &t) { return removes(t.ops); })
           || std::any_of(m_unsent.begin(), m_unsent.end(), [&](const Change &c) { return removes(c.what.ops); });
}

void ServiceClient::forget(const QJsonArray &opIds)
{
    for (const QJsonValue &v : opIds) {
        const QString opId = v.toString();
        m_wrote.remove(opId);
        m_taken.removeIf([&](const Taken &t) { return t.opId == opId; });
    }
}

bool ServiceClient::isMadeAndRemoved(const QString &id) const
{
    const auto makes = [&](const OpList &ops) { return std::any_of(ops.begin(), ops.end(), [&](const Op &op) { return op.kind == Op::ItemCreate && op.id == id; }); };
    if (std::none_of(m_taken.begin(), m_taken.end(), [&](const Taken &t) { return makes(t.ops); })
        && std::none_of(m_unsent.begin(), m_unsent.end(), [&](const Change &c) { return makes(c.what.ops); }))
        return false;
    const QString path = QStringLiteral("content/") + id;
    return std::any_of(m_taken.begin(), m_taken.end(), [&](const Taken &t) { return t.removed.contains(id); })
           || std::any_of(m_unsent.begin(), m_unsent.end(), [&](const Change &c) {
                  return std::any_of(c.what.files.begin(), c.what.files.end(), [&](const proto::FileOp &f) { return f.kind == proto::FileOp::RemoveTree && f.path == path; });
              });
}

QByteArray ServiceClient::expectedIndex()
{
    QByteArray index = knownIndex();
    OpList own, there; // (in the order in which they came into the project of this window)
    for (const Taken &t : std::as_const(m_taken))
        own << t.ops << t.after;
    for (const Change &u : std::as_const(m_unsent))
        own << u.what.ops << u.after;
    if (!index.isEmpty() && !own.isEmpty())
        applyToIndex(&index, own, nullptr, &there);
    return index;
}

// what was captured becomes a change request, compared with what this window knows now: a commit that is told later must not change
// what it means
int ServiceClient::collect()
{
    int made = 0;
    for (const ChangeSet &set : m_follower.capture().takeReady()) {
        Change c;
        QByteArray base;
        for (const FileChange &f : set.files)
            if (f.info.kind == PathKind::Index && f.kind == FileChange::Put) {
                c.indexPath = f.path;
                base = expectedIndex();
                if (base.isEmpty())
                    vault::readFile(m_folder + QLatin1Char('/') + f.path, &base, &m_error); // (no project was read through this follower)
            }
        QStringList skipped;
        if (!changeFromSet(set, base, &c.what, &skipped, &m_error))
            emit problem(QString(), m_error); // (the texts of the set go all the same)
        // An item that is deleted for good loses its files at once and its entry in the project file with the next save. Both go
        // together: else the host could take the one and refuse the other.
        auto inProject = [](const IndexParts &index, const proto::FileOp &f) { return !index.item(classifyTree(f.path).id).isEmpty(); };
        const auto isTree = [](const proto::FileOp &f) { return f.kind == proto::FileOp::RemoveTree; };
        if (std::any_of(c.what.files.begin(), c.what.files.end(), isTree) || (!m_trees.isEmpty() && !c.what.index.isEmpty())) {
            const IndexParts now(c.what.index.isEmpty() ? knownIndex() : c.what.index);
            for (const proto::FileOp &f : std::as_const(m_trees))
                if (!c.what.index.isEmpty() && !inProject(now, f))
                    c.what.files << f;
            if (!c.what.index.isEmpty())
                m_trees.clear();
            c.what.files.removeIf([&](const proto::FileOp &f) {
                if (!isTree(f) || !inProject(now, f))
                    return false;
                if (c.what.index.isEmpty())
                    m_trees << f;
                return true;
            });
        }
        divideDeletions(&c.what, base, c.what.index);
        if (c.what.isEmpty())
            continue;
        c.id = nextId();
        c.seen = m_seen;
        ++made;
        // while the service cannot take anything, what waits is joined: a text that is saved again and again is kept once
        const bool lastOnItsWay = m_unsent.size() == 1 && !m_sentId.isEmpty();
        if (m_refused && !m_unsent.isEmpty() && !lastOnItsWay && m_unsent.last().seen == c.seen) {
            m_unsent.last().what.append(c.what);
            if (!c.indexPath.isEmpty())
                m_unsent.last().indexPath = c.indexPath;
        } else {
            m_unsent << c;
        }
    }
    return made;
}

void ServiceClient::sendNext()
{
    if (m_unsent.isEmpty() || !m_sentId.isEmpty() || !m_link || m_uuid.isEmpty())
        return;
    // (what is too large for one request goes in several, one after the other: the import of a long novel, an emptied Trash)
    if (const QList<WindowChange> parts = dividedChange(m_unsent.first().what); parts.size() > 1) {
        const Change whole = m_unsent.takeFirst();
        for (qsizetype i = 0; i < parts.size(); ++i) {
            Change part = whole;
            part.id = i == 0 ? whole.id : nextId();
            part.what = parts.at(i);
            m_unsent.insert(i, part);
        }
    }
    tellRead();
    const Change &c = m_unsent.first();
    m_sentId = c.id;
    QJsonArray units, blobs;
    for (const proto::Unit &u : unitsOf(c.what))
        units.append(proto::toJson(u));
    for (auto it = c.what.blobs.constBegin(); it != c.what.blobs.constEnd(); ++it)
        blobs.append(QJsonObject{{"hash", it.key()}, {"size", double(it.value().size())}});
    sendMsg(local::msg(local::SUBMIT, {{"id", c.id}, {"uuid", m_uuid}, {"units", units}, {"blobs", blobs}, {"seen", double(c.seen)}}));
    for (auto it = c.what.blobs.constBegin(); it != c.what.blobs.constEnd(); ++it) {
        const QByteArray tid = local::transferOfHash(it.key());
        const QByteArray &d = it.value();
        qint64 off = 0;
        do {
            const QByteArray chunk = d.mid(off, net::limits::kMaxDataBytes);
            m_link->send(Frame::data(tid, quint64(off), chunk));
            off += chunk.size();
        } while (off < d.size());
    }
}

int ServiceClient::sendCaptured()
{
    m_error.clear();
    if (m_uuid.isEmpty() || !m_link)
        return 0;
    const int made = collect();
    if (!m_refused)
        sendNext();
    return made;
}

void ServiceClient::onSubmitted(const QJsonObject &m)
{
    if (m_unsent.isEmpty() || m.value(QStringLiteral("re")).toString() != m_sentId)
        return;
    m_sentId.clear();
    if (!m.value(QStringLiteral("ok")).toBool()) {
        // The service could not keep it (its disk is full, mostly). (0.111.0: before, the change was dropped here without a word.)
        m_error = m.value(QStringLiteral("error")).toString();
        m_refused = true;
        m_again.start();
        emit problem(QString(), m_error);
        emit refused(m_error);
        return;
    }
    const Change c = m_unsent.takeFirst();
    const QString opId = m.value(QStringLiteral("opId")).toString();
    const Outcome end = m_earlyResults.take(opId);
    if (end == Outcome::None)
        m_open << opId;
    if (!m_early.remove(opId)) {
        m_wrote.insert(opId);
        if (!c.what.isEmpty()) {
            Taken t{opId, c.what.ops, c.after, {}, {}};
            for (const proto::FileOp &f : c.what.files)
                if (f.kind == proto::FileOp::Put)
                    t.files.insert(f.path, f.hash);
                else if (f.kind == proto::FileOp::RemoveTree)
                    t.removed << classifyTree(f.path).id;
            m_taken << t;
        }
    }
    if (m_earlyDivided.contains(opId)) {
        const std::pair<QString, OpList> part = m_earlyDivided.take(opId);
        divided(opId, part.first, part.second);
    }
    setOutcome(opId, end);
    if (m_refused) {
        m_refused = false;
        emit takenAgain();
    }
    if (m_earlyNotRemoved.contains(opId))
        keepItems(opId, m_earlyNotRemoved.take(opId));
    sendNext();
}

// The host refused a part of a request: the other part goes on as one of its own, and is this window's like the whole was. (Else its
// commit would be taken in as another device's, over what was changed here since.)
void ServiceClient::divided(const QString &opId, const QString &other, const OpList &ops)
{
    if (!m_wrote.contains(opId)) {
        if (!m_sentId.isEmpty()) // (told before the service's answer gave its operation id)
            m_earlyDivided.insert(opId, {other, ops});
        return;
    }
    const Outcome end = m_earlyResults.take(other);
    if (end == Outcome::None)
        m_open << other;
    qsizetype at = m_taken.size();
    OpList after;
    QHash<QString, QString> files; // (which part has which file does not matter here: both name them)
    QStringList removed;
    for (qsizetype i = 0; i < m_taken.size(); ++i)
        if (m_taken.at(i).opId == opId) {
            m_taken[i].ops.removeIf([&](const Op &op) { return ops.contains(op); });
            at = i + 1;
            after = std::exchange(m_taken[i].after, {});
            files = m_taken.at(i).files;
            removed = m_taken.at(i).removed;
        }
    if (m_early.remove(other) || end == Outcome::NoCommit) {
        if (!after.isEmpty())
            m_taken[at - 1].after = after;
        return;
    }
    m_wrote.insert(other);
    if (!ops.isEmpty() || !after.isEmpty() || !files.isEmpty() || !removed.isEmpty())
        m_taken.insert(at, Taken{other, ops, after, files, removed});
    setOutcome(other, end);
}

void ServiceClient::keepItems(const QString &opId, const QStringList &items)
{
    if (!m_wrote.contains(opId)) {
        if (!m_sentId.isEmpty()) // (told before the service's answer gave its operation id)
            m_earlyNotRemoved.insert(opId, items);
        return;
    }
    if (!m_open.contains(opId))
        m_wrote.remove(opId); // (nothing of it becomes a commit)
    collect(); // (what was saved since was made without them)
    for (Taken &t : m_taken)
        if (t.opId == opId) {
            t.ops.removeIf([&](const Op &op) { return (op.kind == Op::ItemDelete || op.kind == Op::ItemTrash) && items.contains(op.id); });
            t.removed.removeIf([&](const QString &id) { return items.contains(id); });
        }
    m_taken.removeIf([](const Taken &t) { return t.ops.isEmpty() && t.after.isEmpty() && t.files.isEmpty() && t.removed.isEmpty(); });
    emit notRemoved(items);
}

// A moment of a wait for the service.
static void waitAMoment()
{
    QEventLoop l;
    QTimer::singleShot(10, &l, &QEventLoop::quit);
    l.exec();
}

// The wait for this device's own service. Android: it runs in this process, and its answers are posted events. While Android puts the
// program away (Home, the screen off) Qt stops the timers and the sockets and then holds every event loop until the program is back: this
// wait may need none of them, or it would end when the writer comes back, if ever. (A wait for the host needs them: waitAMoment.)
static void waitForTheService()
{
#ifdef Q_OS_ANDROID
    QCoreApplication::sendPostedEvents();
    QThread::msleep(2);
#else
    waitAMoment();
#endif
}

bool ServiceClient::handOver(QString *why, int timeoutMs)
{
    m_follower.capture().flush();
    sendCaptured();
    if (m_refused && m_sentId.isEmpty())
        sendNext(); // (tried again now)
    QElapsedTimer t;
    t.start();
    while (!m_unsent.isEmpty() && !m_sentId.isEmpty() && t.elapsed() < timeoutMs && !m_gone) {
        waitForTheService();
    }
    if (m_unsent.isEmpty() && !m_follower.capture().hasReady())
        return true;
    if (why)
        *why = m_gone                ? tr("The connection to the Live Sync service was lost.")
               : !m_error.isEmpty() ? tr("Live Sync could not keep the changes on this device: %1").arg(m_error)
                                    : tr("The Live Sync service did not answer.");
    return false;
}

QList<FileChange> ServiceClient::unsent()
{
    m_follower.capture().flush();
    collect();
    QList<FileChange> out;
    for (const Change &c : std::as_const(m_unsent)) {
        for (const proto::FileOp &f : c.what.files) {
            FileChange x;
            x.kind = f.kind == proto::FileOp::Put ? FileChange::Put : f.kind == proto::FileOp::Remove ? FileChange::Remove : FileChange::RemoveTree;
            x.path = f.path;
            x.data = c.what.blobs.value(f.hash);
            out << x;
        }
        if (!c.what.index.isEmpty()) {
            FileChange x;
            x.path = c.indexPath;
            x.data = c.what.index;
            out << x;
        }
    }
    return out;
}

void ServiceClient::forgetUnsent()
{
    m_unsent.clear();
    m_sentId.clear();
    m_again.stop();
}

bool ServiceClient::flush(int timeoutMs)
{
    QElapsedTimer t;
    t.start();
    while (busy() && !(m_refused && m_sentId.isEmpty()) && t.elapsed() < timeoutMs && !m_gone) {
        waitAMoment();
    }
    return !busy();
}

// ---------------------------------------------------------------- the commits

void ServiceClient::connectNotify(const QMetaMethod &signal)
{
    if (signal == QMetaMethod::fromSignal(&ServiceClient::eventApplied) && !m_waiting.isEmpty())
        QMetaObject::invokeMethod(this, [this] {
            const QList<QJsonObject> list = std::exchange(m_waiting, {});
            for (const QJsonObject &m : list)
                onEvent(m);
        }, Qt::QueuedConnection);
}

void ServiceClient::onEvent(const QJsonObject &m)
{
    if (m_replaced)
        return; // (the window opens the project anew: what it holds is compared with the state it knows)
    // the project is being opened: what the folder got meanwhile is told once the window listens
    if (!m_waiting.isEmpty() || !isSignalConnected(QMetaMethod::fromSignal(&ServiceClient::eventApplied))) {
        m_waiting << m;
        return;
    }
    // what the window saved before it knows this commit is a change of the state before it
    collect();
    QStringList paths;
    for (const QJsonValue &v : m.value(QStringLiteral("paths")).toArray())
        paths << v.toString();
    // (Android 0.109.2, S-F01) A commit whose answer was lost with the connection is told again when it is back, and the service
    // hands it on as one that is not the window's own: a window opened since does not have it. The window that asked for it has it,
    // and what was typed and saved after it, too, which still waits for the host: read from the file, those words were gone.
    // The other way round, a change of this device that waited since before the program was started again is not in this window:
    // it is read as another's. (The host's own window hears of its commit before it has the answer to its request.)
    const QString opId = m.value(QStringLiteral("opId")).toString();
    const bool own = m_wrote.remove(opId) || (m_host && m.value(QStringLiteral("own")).toBool());
    const QJsonArray allOps = m.value(QStringLiteral("ops")).toArray();
    QJsonArray opsJson = allOps;
    // (0.111.0) The whole copy was made again, and commits of this window are in it: they are told now, and are no other device's. What was
    // changed here since then, in the same place, stays.
    QStringList with;
    for (const QJsonValue &v : m.value(QStringLiteral("with")).toArray())
        with << v.toString();
    if (!with.isEmpty()) {
        OpList mine;
        QMultiHash<QString, QString> files;
        for (const Taken &t : std::as_const(m_taken))
            if (with.contains(t.opId)) {
                mine << t.ops;
                for (auto it = t.files.constBegin(); it != t.files.constEnd(); ++it)
                    files.insert(it.key(), it.value());
            }
        opsJson = QJsonArray();
        for (const QJsonValue &v : allOps)
            if (Op op; !proto::fromJson(v.toObject(), &op) || !mine.contains(op))
                opsJson.append(v);
        paths.removeIf([&](const QString &path) {
            QByteArray now;
            return !isPutHere(path) && files.contains(path) && vault::readFile(m_folder + QLatin1Char('/') + path, &now)
                   && files.contains(path, sha256Hex(now));
        });
    }
    if (own && !std::any_of(m_taken.begin(), m_taken.end(), [&](const Taken &t) { return t.opId == opId; }) && !m_open.contains(opId) && !m_sentId.isEmpty())
        m_early.insert(opId);
    m_notTaken.clear();
    emit eventApplied(qint64(m.value(QStringLiteral("seq")).toDouble()), opId, m.value(QStringLiteral("actor")).toString(), own, opsJson, paths,
                      m.value(QStringLiteral("revs")).toObject());
    // what the window saved while it took the commit in (it hands over its own changes first) is a change of the state before it, too
    collect();
    m_taken.removeIf([&](const Taken &t) { return t.opId == opId; });
    forget(m.value(QStringLiteral("with")).toArray());
    OpList taken, others;
    for (const QJsonValue &v : opsJson)
        if (Op op; !own && proto::fromJson(v.toObject(), &op) && !m_notTaken.contains(op))
            others << op;
    for (const QJsonValue &v : allOps) {
        Op op;
        if (proto::fromJson(v.toObject(), &op) && !m_notTaken.contains(op))
            taken << op;
    }
    m_indexOps << taken;
    // (0.111.0) A change of this window that waits, and another device's that came over it: the window shows the other device's now. Before,
    // the next save took that for a change of the writer, and it stood above the waiting one: a title was gone without a question.
    if (!others.isEmpty()) {
        const auto change = std::find_if(m_unsent.rbegin(), m_unsent.rend(), [](const Change &c) { return !c.what.ops.isEmpty(); });
        if (change != m_unsent.rend())
            change->after << others;
        else if (!m_taken.isEmpty())
            m_taken.last().after << others;
    }
    m_missed << m_notTaken;
    m_notTaken.clear();
    m_seen = qMax(m_seen, qint64(m.value(QStringLiteral("n")).toDouble()));
    // (the service counts what this window was told; a request that waits here is still of the state before)
    sendMsg(local::msg(local::SEEN, {{"uuid", m_uuid}, {"seen", double(m_unsent.isEmpty() ? m_seen : qMin(m_seen, m_unsent.first().seen))}}));
    if (!m_refused)
        sendNext();
}

void ServiceClient::sendLive(const QJsonObject &live) { sendMsg(local::msg(local::LIVE, {{"uuid", m_uuid}, {"live", live}})); }
void ServiceClient::lock(const QStringList &r)
{
    tellRead();
    sendMsg(local::msg(local::LOCK, {{"uuid", m_uuid}, {"resources", QJsonArray::fromStringList(r)}}));
}

// (0.114.0) The files that this window has read since the last time, in one message. It goes before every request that could be made from them.
void ServiceClient::tellRead()
{
    m_readSoon.stop();
    if (m_filesRead.isEmpty() || m_uuid.isEmpty())
        return;
    const QJsonObject files = std::exchange(m_filesRead, QJsonObject());
    sendMsg(local::msg(local::READ, {{"uuid", m_uuid}, {"files", files}}));
}
void ServiceClient::unlock(const QStringList &r) { sendMsg(local::msg(local::UNLOCK, {{"uuid", m_uuid}, {"resources", QJsonArray::fromStringList(r)}})); }
void ServiceClient::askToEdit(const QString &r) { sendMsg(local::msg(local::ASK, {{"uuid", m_uuid}, {"resource", r}})); }
void ServiceClient::cancelAsk(const QString &r) { sendMsg(local::msg(local::CANCEL_ASK, {{"uuid", m_uuid}, {"resource", r}})); }
void ServiceClient::takeOver(const QString &r) { sendMsg(local::msg(local::TAKEOVER, {{"uuid", m_uuid}, {"resource", r}})); }
void ServiceClient::answerEdit(const QString &r, bool handOver, const QString &asker)
{
    sendMsg(local::msg(local::ANSWER, {{"uuid", m_uuid}, {"resource", r}, {"handOver", handOver}, {"asker", asker}}));
}
void ServiceClient::requestBackup() { sendMsg(local::msg(local::ACTION, {{"uuid", m_uuid}, {"action", "requestBackup"}})); }
void ServiceClient::transferHosting(const QString &targetDeviceId)
{
    sendMsg(local::msg(local::ACTION, {{"uuid", m_uuid}, {"action", "transferHosting"}, {"target", targetDeviceId}}));
}
void ServiceClient::stopSharing() { sendMsg(local::msg(local::ACTION, {{"uuid", m_uuid}, {"action", "stopSharing"}})); }

} // namespace collab
} // namespace qb

namespace qb {
namespace collab {
bool ServiceClient::snapshotJob(const QJsonObject &body, QString *code, QString *text, int timeoutMs)
{
    const QString id = nextId();
    QJsonObject b = body;
    b.insert(QStringLiteral("id"), id);
    b.insert(QStringLiteral("uuid"), m_uuid);
    if (m_uuid.isEmpty() || m_gone) {
        if (code)
            *code = QStringLiteral("LINK");
        return false;
    }
    sendMsg(local::msg(local::JOB, b));
    QElapsedTimer t;
    t.start();
    while (!m_answers.contains(id) && t.elapsed() < timeoutMs && !m_gone) {
        QEventLoop l;
        QTimer::singleShot(5, &l, &QEventLoop::quit);
        l.exec();
    }
    if (!m_answers.contains(id)) {
        if (code)
            *code = m_gone ? QStringLiteral("LINK") : QStringLiteral("TIMEOUT");
        return false;
    }
    const QJsonObject r = m_answers.take(id);
    if (code)
        *code = r.value(QStringLiteral("code")).toString();
    if (text)
        *text = r.value(QStringLiteral("text")).toString();
    return r.value(QStringLiteral("ok")).toBool();
}
} // namespace collab
} // namespace qb
