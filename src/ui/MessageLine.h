// 0.94.0: a small message line under the binder. One message at a time, each for 5 seconds (10 seconds when it carries a
// link) or until it is clicked; further messages wait in a queue until the one shown is gone. Used for the backup
// note ("Backup saved." with "Show Folder"), the add-ons' short messages (tool interface 1.2, ToolHost::showMessage)
// and other short notices. The line has no height while it shows nothing.
#pragma once

#include <QList>
#include <QPair>
#include <QQueue>
#include <QString>
#include <QWidget>
#include <functional>

class QLabel;
class QTimer;

namespace qb {

class MessageLine : public QWidget
{
    Q_OBJECT
public:
    explicit MessageLine(QWidget *parent = nullptr);

    // Queues a message. ms <= 0: 5000 (10000 with a link). `tip` is the tooltip of the text.
    void post(const QString &text, int ms = 0, const QString &linkText = QString(), std::function<void()> linkAction = nullptr,
              const QString &tip = QString());
    // The message shown now ("" = none), the number waiting, and the link's label (for the tests).
    QString shownText() const { return m_text; }
    int waiting() const { return int(m_queue.size()); }
    int shownMs() const { return m_shownMs; }
    QLabel *textLabel() const { return m_label; }
    QLabel *linkLabel() const { return m_link; }
    // Ends the message shown now (as a click does); the next one follows.
    void dismiss();
    // 0.100.0 (item 134): true when the message needs more lines than the line shows; a click on it opens the full text in a
    // small window (a message that is not cut off ends with the click, as before).
    bool isCutOff() const;
    void clearAll();
    // 0.103.1: a timed message taken back (waiting or shown), e.g. the window's own note that clearStatusNote ends
    void withdraw(const QString &text);
    // 0.103.1 (item 227): shown at once (the window's own notes: the newest is the one that counts); a message shown just now goes
    // back to the front of the queue and comes again after it
    void postNow(const QString &text, int ms = 0, const QString &linkText = QString(), std::function<void()> linkAction = nullptr);
    // 0.99.0: a standing text ("Model change in progress") shown while no message is: no timer, ended by setStatus("").
    void setStatus(const QString &text);
    QString statusText() const { return standing(QStringLiteral("status")); }
    // 0.103.1 (item 227): standing texts of several senders (a read-only note, Read Aloud's "Preparing Voice"), each under its key; the
    // one set last shows while no timed message does; "" ends it. setStatus is the key "status".
    void setStanding(const QString &key, const QString &text);
    QString standing(const QString &key) const;
    QString shownStanding() const { return m_standing.isEmpty() ? QString() : m_standing.last().second; }
    // 0.103.1 (item 227): one line in the window's bottom line: never hidden, no background of its own, a longer text cut off with
    // "..." (its whole text is the tooltip; a click opens it)
    void setInline(bool on);
    bool isInline() const { return m_inline; }

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

private:
    static constexpr int kMaxLines = 3;
    struct Msg {
        QString text, linkText, tip;
        std::function<void()> action;
        int ms = 5000;
    };
    void showNext();
    void setShown(const QString &text);
    Msg m_current; // the message shown now (for postNow)
    QLabel *m_label, *m_link;
    QTimer *m_timer;
    QQueue<Msg> m_queue;
    std::function<void()> m_action;
    QString m_text;
    QList<QPair<QString, QString>> m_standing; // key, text: the last one shows
    QString m_full;                            // the text the label stands for (inline: maybe cut off)
    bool m_inline = false;
    int m_shownMs = 0;
};

} // namespace qb
