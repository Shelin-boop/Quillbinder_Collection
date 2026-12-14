#include "ui/CoOpWindow.h"

#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/TestSwitches.h"
#include "core/collab/ServiceClient.h"
#include "ui/TextEditor.h"

#include <QSettings>
#include <QTextCursor>
#include <QTextDocument>
#include <QUuid>

namespace qb {

namespace coop = collab::coop;

namespace {

QString resourceOf(const QString &docId) { return QStringLiteral("doc:") + docId; }

// a position of the text before an edit, after it (inside what the edit took away: where the edit stands)
int shifted(int x, const coop::Edit &e)
{
    if (x <= e.pos)
        return x;
    if (x >= e.pos + e.del)
        return x - e.del + int(e.ins.size());
    return e.pos + int(e.ins.size());
}

constexpr int kTintAlpha = 80; // how strong the tint is before it fades (of 255)

// the time after the holder's last change when the token goes. A test build's switch QB_LS_COOP_IDLE_MS sets another (the older
// suites of asking, declining and taking over need a holder that keeps its lock while it waits)
int idleReleaseMs()
{
    bool ok = false;
    const int ms = QB_TEST_ENV_INT("QB_LS_COOP_IDLE_MS", &ok);
    return ok && ms > 0 ? ms : coop::kIdleReleaseMs;
}

} // namespace

CoOpWindow::CoOpWindow(collab::ServiceClient *client, Project *project, QObject *parent)
    : QObject(parent), m_client(client), m_project(project), m_windowId(QUuid::createUuid().toString(QUuid::Id128))
{
    m_clock.start();
    m_send.setSingleShot(true);
    m_send.setInterval(coop::kSendEveryMs);
    connect(&m_send, &QTimer::timeout, this, [this] { sendPending(); });
    m_tick.setInterval(250);
    connect(&m_tick, &QTimer::timeout, this, &CoOpWindow::tick);
    m_tick.start();
}

CoOpWindow::~CoOpWindow() = default;

QString CoOpWindow::colorSetting() { return QSettings().value(QStringLiteral("livesync/coopColor")).toString(); }
bool CoOpWindow::followSetting() { return QSettings().value(QStringLiteral("livesync/coopFollow"), true).toBool(); }
void CoOpWindow::setFollowSetting(bool on) { QSettings().setValue(QStringLiteral("livesync/coopFollow"), on); }

// ---------------------------------------------------------------- the writer

void CoOpWindow::hook(const QString &docId)
{
    if (!m_project)
        return;
    QTextDocument *doc = m_project->docs()->loadedText(docId);
    if (!doc || m_hooked.value(docId) == doc)
        return;
    m_hooked.insert(docId, doc);
    connect(doc, &QTextDocument::contentsChange, this, [this, docId, d = QPointer<QTextDocument>(doc)](int pos, int removed, int added) {
        if (d && m_hooked.value(docId) == d)
            changed(docId, pos, removed, added);
    });
}

void CoOpWindow::lockGranted(const QString &docId)
{
    // the text this window writes on must be the newest: a document that is out of step with the last writer, or whose commit was
    // put off while it was written live, is read from its file first (the keys the editor held are typed after this)
    auto seen = m_watched.find(docId);
    if (m_deferred.contains(docId) || (seen != m_watched.end() && !seen->reader.inStep())) {
        m_deferred.remove(docId);
        emit reloadNow(docId);
    }
    m_deferred.remove(docId);
    hook(docId);
    WriterDoc &w = m_writers[docId];
    w.granted = w.lastChange = now();
    if (!w.started && m_hooked.value(docId)) {
        w.writer.reset(DocumentStore::rawText(m_hooked.value(docId)));
        w.started = true;
    }
    m_releasing.remove(docId);
    // (what this window showed of another writer goes: it writes now)
    if (m_watched.contains(docId)) {
        TextEditor::setCoOpMarks(m_project, docId, TextEditor::CoOpMark());
        m_watched.remove(docId);
    }
}

void CoOpWindow::changed(const QString &docId, int pos, int removed, int added)
{
    if (!m_project || !(m_client->holds(resourceOf(docId)) || m_writers.contains(docId)))
        return;
    QTextDocument *doc = m_hooked.value(docId);
    if (!doc)
        return;
    WriterDoc &w = m_writers[docId];
    const int last = doc->characterCount() - 1;
    if (!w.started) {
        // the change is in the text already: the first message is the whole text
        w.writer.reset(DocumentStore::rawText(doc));
        w.started = true;
        if (w.granted == 0)
            w.granted = now();
    } else if (pos < 0 || qint64(pos) + removed > w.writer.shadow().size()) {
        w.writer.reset(DocumentStore::rawText(doc)); // (Qt counted the end of the document: the whole text next)
    } else {
        QTextCursor c(doc);
        c.setPosition(qBound(0, pos, last));
        c.setPosition(qBound(0, pos + added, last), QTextCursor::KeepAnchor);
        if (!w.writer.change(pos, removed, c.selectedText()))
            return; // a change of format only: the commit carries it
        if (w.writer.shadow().size() != last)
            w.writer.reset(DocumentStore::rawText(doc)); // (out of step with the document: the whole text next)
    }
    w.lastChange = now();
    w.editsSinceFull = true;
    m_releasing.remove(docId);
    // (QTimer::start(ms) keeps ms as its interval: always given)
    if (!m_send.isActive() || m_send.remainingTime() > coop::kSendEveryMs)
        m_send.start(coop::kSendEveryMs);
}

void CoOpWindow::sendPending(const QString &only, bool full)
{
    if (!m_project)
        return;
    const QColor own(colorSetting());
    for (auto it = m_writers.begin(); it != m_writers.end(); ++it) {
        const QString &docId = it.key();
        WriterDoc &w = it.value();
        if (!w.started || (!only.isEmpty() && docId != only))
            continue;
        const bool fullDue = full || (w.editsSinceFull && now() - w.lastFull >= coop::kFullEveryMs);
        if (!w.writer.hasPending() && !fullDue)
            continue;
        TextEditor *ed = TextEditor::writingEditor(m_project, docId);
        QJsonObject body = w.writer.take(docId, ed ? ed->textCursor().position() : -1, fullDue);
        if (body.isEmpty())
            continue;
        if (body.value(QStringLiteral("full")).toBool()) {
            w.lastFull = now();
            w.editsSinceFull = false;
        }
        if (own.isValid())
            body.insert(QStringLiteral("color"), own.name());
        body.insert(QStringLiteral("w"), m_windowId);
        m_client->sendLive(body);
        ++m_sent;
    }
    // (while it types, a full copy is due every 2 s: the timer comes back for it)
    for (const WriterDoc &w : std::as_const(m_writers))
        if (w.editsSinceFull && !m_send.isActive())
            m_send.start(int(qMax<qint64>(coop::kSendEveryMs, coop::kFullEveryMs - (now() - w.lastFull))));
}

void CoOpWindow::startRelease(const QString &docId)
{
    if (!m_project || m_releasing.contains(docId))
        return;
    // the watchers get the text as it is, then the host gets it as a change, and only then the token goes
    sendPending(docId, true);
    QString err;
    if (!m_project->save(&err)) {
        // (what was not saved never reached the host: giving the token up now would lose it; the writer keeps it and the
        // release is tried again in a few seconds, while the program's own message tells about the save)
        if (auto it = m_writers.find(docId); it != m_writers.end())
            it->retryAt = now() + 3000;
        return;
    }
    m_client->sendCaptured();
    m_releasing.insert(docId, now());
}

// ---------------------------------------------------------------- the watcher

void CoOpWindow::take(const QJsonObject &live)
{
    coop::Message m;
    if (!m_project || !coop::read(live, &m) || m.window == m_windowId)
        return;
    if (m_writers.contains(m.doc) && m_client->holds(resourceOf(m.doc)))
        return; // (this window writes it itself)
    WatchedDoc &w = m_watched[m.doc];
    const QString key = m.from + QLatin1Char('/') + m.window;
    if (w.writerKey != key) {
        w.reader = coop::Reader();
        w.writerKey = key;
    }
    w.lastAt = now();
    w.name = m.name.isEmpty() ? tr("another device") : m.name;
    w.color = m.color.isEmpty() ? coop::standardColor(m.from) : QColor(m.color);
    QTextDocument *doc = m_project->docs()->loadedText(m.doc);
    if (!doc) {
        w.reader.lose(); // (not shown here: its commit brings it)
        return;
    }
    QString raw = DocumentStore::rawText(doc);
    QList<coop::Edit> edits;
    const coop::Reader::Result r = w.reader.take(m, raw, &edits);
    if (r == coop::Reader::Result::Applied) {
        QList<QPair<int, QPair<int, QString>>> list;
        for (const coop::Edit &e : edits)
            list << qMakePair(e.pos, qMakePair(e.del, e.ins));
        if (!m_project->docs()->applyLive(m.doc, list)) {
            w.reader.lose();
        } else {
            ++m_applied;
            for (const coop::Edit &e : edits) {
                for (Tint &t : w.tints) {
                    const int a = shifted(t.start, e), b = shifted(t.start + t.length, e);
                    t.start = a;
                    t.length = qMax(0, b - a);
                }
                if (!e.ins.isEmpty())
                    w.tints << Tint{e.pos, int(e.ins.size()), now()};
            }
            while (w.tints.size() > 200)
                w.tints.removeFirst();
        }
    }
    if (r == coop::Reader::Result::Applied || r == coop::Reader::Result::Same) {
        const int cursor = qBound(-1, m.cursor, int(raw.size()));
        // 0.106.2 (item 263): a move of the writer (new text or another cursor place; a full copy of the same text is none)
        if ((r == coop::Reader::Result::Applied && !edits.isEmpty()) || cursor != w.cursor) {
            w.movedAt = now();
            w.moved = true;
        }
        w.cursor = cursor;
    }
    updateMarks(m.doc, w, now());
    if (followSetting() && w.reader.inStep() && w.cursor >= 0)
        TextEditor::revealIn(m_project, m.doc, w.cursor);
}

void CoOpWindow::updateMarks(const QString &docId, WatchedDoc &w, qint64 t)
{
    TextEditor::CoOpMark mark;
    mark.color = w.color;
    if (t - w.lastAt < coop::kLiveForMs && w.reader.inStep()) {
        mark.cursor = w.cursor;
        // 0.106.2 (item 263): the name plate covers part of the line above: it goes 2 s after the writer's last move, and comes back
        // with the next
        if (t - w.movedAt < coop::kPlateMs)
            mark.name = w.name;
    }
    for (int i = int(w.tints.size()) - 1; i >= 0; --i)
        if (t - w.tints[i].born >= coop::kTintMs || w.tints[i].length <= 0)
            w.tints.removeAt(i);
    for (const Tint &tint : std::as_const(w.tints)) {
        const qint64 age = t - tint.born;
        const qint64 fade = coop::kTintMs - 1000; // full strength until the last second
        const int alpha = age < fade ? kTintAlpha : int(kTintAlpha * (coop::kTintMs - age) / 1000);
        mark.tints << TextEditor::CoOpTint{tint.start, tint.length, alpha};
    }
    if (mark.isEmpty() && !w.marked)
        return;
    TextEditor::setCoOpMarks(m_project, docId, mark);
    w.marked = !mark.isEmpty();
}

qint64 CoOpWindow::sinceMoved(const QString &docId) const
{
    const auto it = m_watched.constFind(docId);
    return it == m_watched.constEnd() || !it->moved ? -1 : now() - it->movedAt;
}

bool CoOpWindow::deferReload(const QString &docId)
{
    auto it = m_watched.find(docId);
    if (it == m_watched.end() || !it->reader.inStep() || now() - it->lastAt > coop::kLiveForMs)
        return false;
    m_deferred.insert(docId);
    return true;
}

void CoOpWindow::readAgain(const QString &docId)
{
    m_deferred.remove(docId);
    auto it = m_watched.find(docId);
    if (it == m_watched.end())
        return;
    it->reader.lose();
    it->tints.clear();
    updateMarks(docId, *it, now());
}

// ---------------------------------------------------------------- the clock

void CoOpWindow::tick()
{
    if (!m_project)
        return;
    const qint64 t = now();
    // the writer: the token goes 5 s after the last change, once the host has the text
    const QStringList writing = m_writers.keys();
    for (const QString &docId : writing) {
        WriterDoc &w = m_writers[docId];
        const bool holds = m_client->holds(resourceOf(docId));
        if (!holds && t - w.granted > 3000) {
            // (given up, taken away, or never held after all: nothing more of it goes out)
            m_writers.remove(docId);
            m_releasing.remove(docId);
            continue;
        }
        if (m_releasing.contains(docId)) {
            if (!m_client->busy()) {
                m_client->unlock({resourceOf(docId)});
                m_releasing.remove(docId);
                m_writers.remove(docId);
            }
            continue;
        }
        if (holds && t - w.lastChange >= idleReleaseMs() && t >= w.retryAt)
            startRelease(docId);
    }
    // the watcher: the marks fade; a document written live is read from its commit once the writing stopped
    const QStringList watched = m_watched.keys();
    for (const QString &docId : watched) {
        WatchedDoc &w = m_watched[docId];
        updateMarks(docId, w, t);
        if (t - w.lastAt > coop::kLiveForMs && w.tints.isEmpty() && !w.marked && !m_deferred.contains(docId))
            m_watched.remove(docId);
    }
    const QStringList deferred(m_deferred.begin(), m_deferred.end());
    for (const QString &docId : deferred) {
        auto it = m_watched.constFind(docId);
        if (it != m_watched.constEnd() && it->reader.inStep() && t - it->lastAt <= coop::kLiveForMs)
            continue;
        m_deferred.remove(docId);
        emit reloadNow(docId);
    }
}

void CoOpWindow::stop()
{
    m_send.stop();
    m_tick.stop();
    if (m_project)
        for (auto it = m_watched.constBegin(); it != m_watched.constEnd(); ++it)
            if (it->marked)
                TextEditor::setCoOpMarks(m_project, it.key(), TextEditor::CoOpMark());
    m_watched.clear();
    m_writers.clear();
    m_releasing.clear();
    m_deferred.clear();
}

} // namespace qb
