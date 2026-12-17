#pragma once
// 0.105.0 (item 250): Co-Op, live writing in Live Sync. One write token per document: the document's lock of Live Sync (Locks.h).
// The window that holds it writes; the others watch, read-only. The token is free 5 s after the holder's last change (the holder's
// window saves, waits until the host has the change, then gives the lock up), and the next one takes it by typing (the lock at the
// first key, as before). There is no mode and no setting: every shared project works this way.
//
// While the holder types, a fast one-way stream goes writer -> host -> watchers (message LIVE, not saved anywhere): the changes of
// the document's text as edits of its raw text (QTextDocument::toRawText: one character per cursor position), the writer's cursor,
// name and color. The saved commits stay the safety net: a watcher that falls out of step (a missed message, a change the stream
// cannot carry, such as a table or a picture) waits for the next full copy of the text, which the writer sends every 2 s while it
// types, and for the commit that follows the writer's last change, which it then reads as before.
//
// This file has no widgets and no network: the arithmetic of the stream, so that the suites check it rule by rule.
#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace qb {
namespace collab {
namespace coop {

constexpr int kIdleReleaseMs = 5000; // the token is given up this long after the holder's last change
constexpr int kSendEveryMs = 80;     // the writer sends at most this often
constexpr int kFullEveryMs = 2000;   // and a full copy of the text this often while it types
constexpr int kTintMs = 5000;        // new text stays in the writer's color this long
constexpr int kLiveForMs = 8000;     // a watcher counts a document as written live this long after the last message
constexpr int kPlateMs = 2000;       // 0.106.2 (item 263): the writer's name plate shows this long after the writer's last move
constexpr int kAskAgainForMs = 8000; // 0.106.2: a refused lock is asked for again this long while the editor holds keys (askAgain)
constexpr int kMaxPiece = 4096;      // the longest text one edit carries (a longer one: the watchers wait for the next full copy)
constexpr int kMaxEdits = 200;       // edits in one message
constexpr int kMaxChunks = 256;      // pieces of a full copy (kMaxPiece each: about 1 M characters)

struct Edit {
    int pos = 0;     // where, in the raw text before this edit
    int del = 0;     // characters taken away there
    QString ins;     // what is put there
    bool operator==(const Edit &o) const { return pos == o.pos && del == o.del && ins == o.ins; }
};

// A sum of the raw text that both sides compute (FNV-1a over the UTF-16 units)
quint32 sumOf(const QString &raw);
// The one replacement that makes `from` into `to` (their common start and end left out); empty (del 0, ins "") when equal
Edit diff(const QString &from, const QString &to);
// Applies the edit to a string; false when it does not fit (a position or length outside the text)
bool apply(QString &raw, const Edit &e);
// 0.106.2: a watcher's editor holds keys and its lock was refused. True: ask again (for kAskAgainForMs at most): the other writer has
// not changed the text for 4 s (`sinceOtherMoved`, ms since its last change or cursor move as the watcher saw it; -1: none seen), so
// its token is about to go (kIdleReleaseMs after its last change; found by S-F12 over the internet: the first letters were lost).
// False: the other writes, and the keys are let go at once (item 272: a watcher's keys are not taken while the other writes, and
// must not come in later either; found by S-F11 when the asking again took them in once the writer stopped)
bool askAgain(qint64 sinceOtherMoved, qint64 askingFor);
// Text the stream carries as it is: no picture or object (U+FFFC) and no table's frame marks (U+FDD0, U+FDD1): the watchers could not
// put those back from characters
bool carriable(const QString &piece);

// The writer's side of one document: the text as the watchers have it (the shadow), the edits since the last message.
class Writer
{
public:
    void reset(const QString &raw); // the document's raw text when the writer starts (a full copy goes out first)
    // A change of the document (QTextDocument::contentsChange: at `pos`, `removed` characters went, and `inserted` is the text that
    // stands there now). Returns false when the text did not change (a change of format only). A change the stream cannot carry makes
    // the next message a full copy instead.
    bool change(int pos, int removed, const QString &inserted);
    bool hasPending() const { return !m_edits.isEmpty() || m_needFull; }
    bool needsFull() const { return m_needFull; }
    void wantFull() { m_needFull = true; }
    const QString &shadow() const { return m_shadow; }
    // the message body for the edits since the last one (or a full copy when one is due); empty when there is nothing to send
    QJsonObject take(const QString &doc, int cursor, bool forceFull = false);
    int seq() const { return m_seq; }

private:
    QString m_shadow;
    QList<Edit> m_edits;
    bool m_needFull = true;
    int m_seq = 0;
};

// One message of the stream as it was read (and checked)
struct Message {
    QString doc;           // the document's id
    int seq = 0;           // counts the writer's messages of this document, from 1
    QList<Edit> edits;     // in order
    bool full = false;     // `text` is the whole raw text
    QString text;
    int length = -1;       // the raw text's length after the message
    quint32 sum = 0;       // its sum
    int cursor = -1;       // the writer's cursor after it
    QString name, color;  // the writer, as the host names it, and its color (#rrggbb)
    QString from;          // the writer's device id (set by the host)
    QString window;        // the writing window's own id (a window ignores its own messages)
};
// What a message may hold (sizes, kinds); false with the reason
bool read(const QJsonObject &o, Message *out, QString *why = nullptr);
QJsonObject write(const Message &m);

// The watcher's side of one document: whether it is in step with the writer.
class Reader
{
public:
    enum class Result { Applied, Same, OutOfStep, Ignored };
    // `raw` is the document's raw text now; `edits` are what to do to it (one replacement for a full copy). Applied: the edits were
    // made in `raw`; Same: nothing to do; OutOfStep: the document stays as it is until the next full copy.
    Result take(const Message &m, QString &raw, QList<Edit> *edits);
    bool inStep() const { return m_inStep; }
    int seq() const { return m_seq; }
    void lose() { m_inStep = false; } // the document was read again from its file (a commit): only a full copy brings it in step

private:
    int m_seq = 0;
    bool m_inStep = false;
};

// A color for a device that has none chosen: one of twelve that are told apart easily, by the device id
QColor standardColor(const QString &deviceId);
// The color of this device as the setting has it (livesync/coopColor), else the standard one
QColor ownColor(const QString &settingValue, const QString &deviceId);
// 0.106.2 (item 264): the twelve standard colors, and whether two colors are too much alike to tell two writers apart
QList<QColor> standardColors();
bool alike(const QColor &a, const QColor &b);
// 0.106.2 (item 264): the color the host gives a device in a shared session, so that no two of its devices have one alike: the color
// the device asked for (its own from Options) when no other device of the session has one alike, else its standard color when that is
// free, else the first free one of the twelve (when all twelve are taken: its standard color)
QColor freeColor(const QString &deviceId, const QColor &asked, const QList<QColor> &taken);

} // namespace coop
} // namespace collab
} // namespace qb
