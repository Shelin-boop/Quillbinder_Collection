// Quillbinder: the words an on-screen keyboard writes (see Mobile.h, keyboardWord). Android 0.109.2.
//
// An on-screen keyboard holds the word at the cursor: the one that is being written, and also a finished one, as soon as the cursor stands
// in it. Android's own text fields leave such a word in the text and only mark it. Qt takes it out of the document, shows it as a text
// that is not there yet, and puts it back when the keyboard lets it go:
//   - a save in between was without the word, and so was a shared document on the other devices;
//   - it came back as a new text, with the format of the character before it: bold, a comment or a footnote on it were gone;
//   - it came in without a key: a shared document was not asked for, revision colors and the corrections while typing did nothing. Many
//     keyboards send Enter this way as well, as a text of one line break: an empty item did not end its list, a heading followed a
//     heading, and a script did not go on to its next element. (A field of one line gets "Done" or "Next".)
// Here every word stays in the text. What the keyboard changes in it is typed and deleted as with keys, and only what is different; and
// Qt's part for Android is told at once that nothing is held (QInputMethod::commit). It then keeps the word marked for the keyboard only,
// a state of its own for a cursor outside the marked word, and names the word's place in the text with the next change.
#include "android/Mobile.h"
#include "ui/TextEditor.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QCompleter>
#include <QCoreApplication>
#include <QGraphicsScene>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScreen>
#include <QTextBlock>
#include <QTextBoundaryFinder>
#include <QTextDocument>
#include <QTextEdit>
#include <QTimer>
#include <QWindow>

namespace qb {
namespace mobile {
namespace {

constexpr int kTypedAtMost = 200; // a longer text (the keyboard's clipboard) goes in as one piece

// the text of a field: its document, or a field of one line itself
int lengthOf(const QObject *text)
{
    const auto *d = qobject_cast<const QTextDocument *>(text);
    return d ? d->characterCount() - 1 : int(static_cast<const QLineEdit *>(text)->text().size());
}

QString textIn(const QObject *text, int from, int length)
{
    const auto *d = qobject_cast<const QTextDocument *>(text);
    if (!d)
        return static_cast<const QLineEdit *>(text)->text().mid(from, length);
    QString s;
    s.reserve(length);
    for (int i = from; i < from + length; ++i) {
        const QChar c = d->characterAt(i);
        s += c == QChar::ParagraphSeparator || c == QChar::LineSeparator ? QChar(QLatin1Char('\n')) : c;
    }
    return s;
}

// what the writer writes in: an editor, a field of one or more lines, or the text of a board that is being edited
struct Field {
    explicit Field(QObject *o) : edit(qobject_cast<QTextEdit *>(o)), plain(qobject_cast<QPlainTextEdit *>(o)), line(qobject_cast<QLineEdit *>(o))
    {
        // (a password, a pattern to fill in, or an end that is added while one writes: Qt's own way)
        if (line && (line->echoMode() != QLineEdit::Normal || !line->inputMask().isEmpty()
                     || (line->completer() && line->completer()->completionMode() == QCompleter::InlineCompletion)))
            line = nullptr;
        const auto *view = qobject_cast<QGraphicsView *>(o);
        const QGraphicsItem *focus = view && view->scene() ? view->scene()->focusItem() : nullptr;
        item = focus ? qobject_cast<QGraphicsTextItem *>(const_cast<QGraphicsItem *>(focus)->toGraphicsObject()) : nullptr;
    }
    explicit operator bool() const { return edit || plain || line || item; }
    bool writable() const
    {
        return edit ? !edit->isReadOnly() : plain ? !plain->isReadOnly() : line ? !line->isReadOnly() : item->textInteractionFlags().testFlag(Qt::TextEditable);
    }
    QObject *text() const { return edit ? edit->document() : plain ? plain->document() : line ? static_cast<QObject *>(line) : item->document(); }
    QTextCursor cursor() const { return edit ? edit->textCursor() : plain ? plain->textCursor() : item->textCursor(); }
    int position() const { return line ? line->cursorPosition() : cursor().position(); }
    int anchor() const
    {
        if (!line)
            return cursor().anchor();
        return !line->hasSelectedText() ? position() : line->selectionStart() == position() ? line->selectionEnd() : line->selectionStart();
    }
    void setCursor(int anchorTo, int to) const
    {
        // (nothing when it stands there: a format that was switched on for the next letter belongs to the cursor)
        if (anchor() == anchorTo && position() == to)
            return;
        if (line) {
            if (anchorTo == to)
                line->setCursorPosition(to);
            else
                line->setSelection(anchorTo, to - anchorTo);
            return;
        }
        QTextCursor c = cursor();
        c.setPosition(anchorTo);
        c.setPosition(to, QTextCursor::KeepAnchor);
        if (edit)
            edit->setTextCursor(c);
        else if (plain)
            plain->setTextCursor(c);
        else
            item->setTextCursor(c);
    }

    QTextEdit *edit;
    QPlainTextEdit *plain;
    QLineEdit *line;
    QGraphicsTextItem *item;
};

class Words : public QObject
{
public:
    explicit Words(QObject *parent) : QObject(parent)
    {
        if (QInputMethod *im = QGuiApplication::inputMethod())
            connect(im, &QInputMethod::visibleChanged, this, [this] {
                if (m_changed && m_region)
                    startAgainSoon();
            });
    }

    std::function<void()> commit = [] { QGuiApplication::inputMethod()->commit(); };
    std::function<bool()> reset = [] { // (not while the keyboard is closed: some keyboards would open again)
        const bool open = QGuiApplication::inputMethod()->isVisible();
        if (open)
            QGuiApplication::inputMethod()->reset();
        return open;
    };

    bool take(QObject *o, const QInputMethodEvent *e)
    {
        if (m_telling) { // (Qt hands the word back, as asked below: it is in the text already, and the cursor is where it belongs)
            m_held = false;
            return true;
        }
        const Field f(o);
        if (!f)
            return false;
        const QString marked = e->preeditString(), given = e->commitString();
        const int length = e->replacementLength();
        if (marked.isEmpty() && given.isEmpty() && length == 0)
            return cursorOnly(f, e);
        if (!f.writable()) { // (Qt would write into it: a shared document that another device took over a moment ago)
            forget();
            if (!marked.isEmpty())
                letGo();
            return true;
        }
        if (!marked.isEmpty() && !given.isEmpty())
            return false; // (Android's part never sends both)
        for (const QInputMethodEvent::Attribute &a : e->attributes())
            if (a.type == QInputMethodEvent::MimeData)
                return false; // (a picture from the keyboard)
        const QString text = marked.isEmpty() ? given : marked;
        if (f.line && (text.contains(QLatin1Char('\n')) || text.contains(QLatin1Char('\t'))))
            return false;
        QObject *const d = f.text();
        const int position = f.position(), left = qMin(position, f.anchor()), right = qMax(position, f.anchor());
        if (o != m_object || d != m_in || (length == 0 && !m_held))
            forget(); // (also a new word, or Enter: without a word to replace, Qt has none)

        // the place in the text that this is about
        int from = position, old = 0;
        bool over = false;
        if (length > 0) {
            from += e->replacementStart();
            old = length;
        } else if (m_held && !m_text.isEmpty()) { // (Qt still takes the word for one that is not in the text)
            from = m_from;
            old = int(m_text.size());
        } else if (left < right) {
            from = left;
            over = true;
        }
        const bool tracked = old > 0 && !m_text.isEmpty() && from == m_from && old == m_text.size();
        const bool inside = from >= 0 && from + old <= lengthOf(d);
        if (!inside && text.isEmpty() && !tracked)
            return false;
        const QString there = inside ? textIn(d, from, old) : QString();
        const bool same = old > 0 && there == text; // (a word that is only marked)
        if (inside && there == m_text)
            m_changed = false;
        const QPointer<QObject> to(o);
        const QPointer<QObject> in(d);
        bool asMeant = false;
        if (!same && (!inside || (m_changed && tracked))) {
            // The text was changed by something else, and the keyboard does not know it yet: its place may be a wrong one. Only what is
            // new is written, at the cursor, and at most one letter goes.
            const Part p = different(tracked ? m_text : QString(), text);
            type(o, p.in.isEmpty() && p.out == 1, p.in);
        } else {
            const int before = lengthOf(d) - (over ? right - left : 0);
            // (against what the keyboard wrote there: a mark that became a curly one, a letter that became a capital, stay so)
            const Part p = over ? Part{0, 0, text} : same ? Part() : different(tracked ? m_text : there, text);
            const int a = from + p.before, b = a + p.out;
            if (!over && (p.out > 0 || !p.in.isEmpty())) {
                if (p.out == 1 && p.in.isEmpty() && position == b)
                    f.setCursor(b, b); // (one letter: Backspace itself)
                else
                    f.setCursor(a, b);
            }
            type(o, p.out > 0 && p.in.isEmpty(), p.in);
            asMeant = to && in && lengthOf(in) - before == int(text.size()) - old;
            const Field g(o); // (what was typed may have changed the item that is written in)
            if (asMeant && g && g.text() == in) {
                int at = int(text.size());
                if (text.isEmpty()) // (deleted elsewhere: the cursor stays)
                    at = position >= from + old ? position - old - from : qMin(position - from, 0);
                for (const QInputMethodEvent::Attribute &x : e->attributes())
                    if (x.type == QInputMethodEvent::Cursor && !marked.isEmpty())
                        at = qBound(0, x.start, int(text.size()));
                g.setCursor(from + at, from + at);
            }
        }
        if (!to || !in)
            return true;
        const bool again = length > 0 && !marked.isEmpty() && (same || (tracked && marked == m_text)); // (Qt holds this place from now on)
        if (text.isEmpty()) {
            forget();
            return true;
        }
        remember(o, in, from, text);
        m_changed = !asMeant;
        m_region = again;
        if (!marked.isEmpty()) {
            m_held = true;
            letGo();
        } else {
            m_held = false;
        }
        if (m_changed && m_region)
            startAgainSoon();
        return true;
    }

    // A key from Android itself (Backspace, a letter of an attached keyboard): the keyboard has let its word go before it.
    void keyCame() { m_region = false; }
    bool passing() const { return m_passing; }

private:
    void letGo() // Qt's part for Android is told that the keyboard holds nothing
    {
        m_telling = true;
        commit();
        m_telling = false;
    }

    struct Part {
        int before = 0; // what is the same at the start
        int out = 0;    // what goes
        QString in;     // what comes
    };
    static Part different(const QString &was, const QString &now)
    {
        const int least = int(qMin(was.size(), now.size()));
        int p = 0, s = 0;
        while (p < least && was.at(p) == now.at(p))
            ++p;
        if (p > 0 && was.at(p - 1).isHighSurrogate()) // (never between the two halves of one character)
            --p;
        while (s < least - p && was.at(was.size() - 1 - s) == now.at(now.size() - 1 - s))
            ++s;
        if (s > 0 && was.at(was.size() - s).isLowSurrogate())
            --s;
        return {p, int(was.size()) - p - s, now.mid(p, now.size() - p - s)};
    }

    // The keyboard moves the cursor or selects. (Qt's text part would take the marks of the spelling off the paragraph.)
    static bool cursorOnly(const Field &f, const QInputMethodEvent *e)
    {
        const QTextBlock block = f.line ? QTextBlock() : f.cursor().block();
        if (!block.isValid() || !block.layout()->preeditAreaText().isEmpty())
            return false;
        const QInputMethodEvent::Attribute *place = nullptr;
        for (const QInputMethodEvent::Attribute &a : e->attributes()) {
            if (a.type == QInputMethodEvent::Selection && !place)
                place = &a;
            else if (a.type != QInputMethodEvent::Cursor)
                return false;
        }
        if (!place)
            return false;
        const int last = lengthOf(f.text()), at = block.position() + place->start;
        f.setCursor(qBound(0, at, last), qBound(0, at + place->length, last));
        return true;
    }

    // as keys, so that everything that belongs to typing happens
    void type(QObject *o, bool backspace, const QString &text)
    {
        const QPointer<QObject> to(o);
        m_typing = true;
        if (backspace)
            key(o, Qt::Key_Backspace, QStringLiteral("\b"));
        auto *editor = qobject_cast<TextEditor *>(o);
        if (text.size() > kTypedAtMost && (!editor || editor->mayChangeNow())) { // (else the keys wait for the shared document)
            QInputMethodEvent all;
            all.setCommitString(text);
            m_passing = true;
            QCoreApplication::sendEvent(o, &all);
            m_passing = false;
        } else {
            QTextBoundaryFinder letters(QTextBoundaryFinder::Grapheme, text);
            for (int at = 0, next; to && at < text.size(); at = next) {
                next = int(letters.toNextBoundary());
                if (next <= at)
                    next = int(text.size());
                const QString one = text.mid(at, next - at);
                if (one.at(one.size() - 1) == QLatin1Char('\n')) // (also "\r\n")
                    key(o, Qt::Key_Return, QStringLiteral("\r"));
                else if (one == QLatin1String("\t"))
                    key(o, Qt::Key_Tab, one);
                else
                    key(o, one.size() == 1 ? int(one.at(0).toUpper().unicode()) : int(Qt::Key_unknown), one);
            }
        }
        m_typing = false;
    }

    static void key(QObject *o, int code, const QString &text)
    {
        QKeyEvent k(QEvent::KeyPress, code, Qt::NoModifier, text);
        // (the list that the field has opened gets the keys first, as on a computer: Enter takes its line)
        QWidget *list = QApplication::activePopupWidget();
        QCoreApplication::sendEvent(list && list->focusProxy() == o ? list : o, &k);
    }

    void remember(QObject *o, QObject *in, int from, const QString &text)
    {
        if (in != m_in) {
            disconnect(m_watch);
            const auto look = [this] { otherChange(); };
            if (auto *d = qobject_cast<QTextDocument *>(in))
                m_watch = connect(d, &QTextDocument::contentsChange, this, look);
            else
                m_watch = connect(static_cast<QLineEdit *>(in), &QLineEdit::textChanged, this, look);
        }
        m_object = o;
        m_in = in;
        m_from = from;
        m_text = text;
        m_stands = textIn(in, from, qBound(0, lengthOf(in) - from, int(text.size())));
    }
    // the text was changed, not by the keyboard: Undo, another device of a shared document ...
    void otherChange()
    {
        if (m_typing || m_changed || m_text.isEmpty() || !m_in
            || (m_from + m_stands.size() <= lengthOf(m_in) && textIn(m_in, m_from, int(m_stands.size())) == m_stands))
            return;
        m_changed = true;
        if (m_region)
            startAgainSoon();
    }
    void forget()
    {
        disconnect(m_watch);
        m_object = nullptr;
        m_in = nullptr;
        m_text.clear();
        m_stands.clear();
        m_from = 0;
        m_held = m_changed = m_region = false;
    }

    // The text is not what the keyboard takes it for, and Qt goes on with its old place: the keyboard reads the text again.
    void startAgainSoon()
    {
        if (m_soon)
            return;
        m_soon = true;
        QTimer::singleShot(0, this, [this] {
            m_soon = false;
            if (!m_changed || !m_object)
                return;
            if (QGuiApplication::focusObject() != m_object)
                forget(); // (Qt started again itself)
            else if (reset())
                forget();
        });
    }

    QPointer<QObject> m_object;
    QPointer<QObject> m_in; // the text of this field: see textIn()
    QMetaObject::Connection m_watch;
    int m_from = 0;
    QString m_text;          // the word at m_from, as the keyboard wrote it
    QString m_stands;        // ... and as it stands in the text
    bool m_held = false;     // Qt still takes it for a word that is not in the text
    bool m_region = false;   // Qt will replace this place with the keyboard's next change
    bool m_changed = false;  // the text there is another one now
    bool m_telling = false, m_typing = false, m_passing = false, m_soon = false;
};

Words *s_words = nullptr;
Words *words()
{
    if (!s_words)
        s_words = new Words(qApp);
    return s_words;
}

} // namespace

bool keyboardWord(QObject *o, const QInputMethodEvent *e)
{
    Words *w = words();
    return !w->passing() && w->take(o, e);
}

void keyboardKey() { words()->keyCame(); }

// (Android 0.116.0) A list one can also write in adds the end of an entry while one writes: after "E" there is "Evening", and "vening" is marked, so
// the next letter takes its place. In an Android program Qt marks that end only in a field that wants no suggestions from the keyboard
// (QLineEditPrivate::completionHighlighted). In all others it stayed in the text, unmarked, and the next letters came before it: "Evening" written
// letter by letter became something like "Evveenniinngg". The list asks the keyboard (the field takes that from it), the field decides about the mark.
void addedEnd(QWidget *w)
{
    auto *line = qobject_cast<QLineEdit *>(w);
    const QCompleter *c = line ? line->completer() : nullptr;
    if (!c || c->completionMode() != QCompleter::InlineCompletion)
        return;
    const Qt::InputMethodHints hints = line->inputMethodHints() | Qt::ImhNoPredictiveText;
    if (auto *box = qobject_cast<QComboBox *>(line->parentWidget()))
        box->setInputMethodHints(hints);
    line->setInputMethodHints(hints);
}

// Qt gives the keys to the window that opened last, also when it is a list that a field opens while one writes in it (QCompleter: the quick
// search, the names in a script). The on-screen keyboard closed then, as a list takes no text: after two letters it was gone. As a window of
// the kind that help texts have, the list leaves the keys, and with them the keyboard, to the field; Qt still treats the widget as the open
// popup, so that keys, a tap on a line and a tap beside the list do what they do on a computer.
void suggestionList(QWidget *w)
{
    auto *list = qobject_cast<QAbstractItemView *>(w);
    QWidget *field = list && list->windowType() == Qt::Popup ? list->focusProxy() : nullptr;
    QWindow *window = field ? list->windowHandle() : nullptr;
    if (!window || !field->screen())
        return;
    const QInputMethod *im = QGuiApplication::inputMethod();
    const Qt::WindowType kind = im->isVisible() ? Qt::ToolTip : Qt::Popup;
    if (!window->isVisible() && window->type() != kind)
        window->setFlags((window->flags() & ~Qt::WindowType_Mask) | kind);
    if (!im->isVisible())
        return;
    // it stands above the keyboard: below the line where there is room for some rows, else above it
    const QRect area = field->screen()->availableGeometry();
    const int bottom = qMin(area.bottom() + 1, keyboardTop(field));
    QRect line = field->rect();
    if (const auto *edit = qobject_cast<QTextEdit *>(field))
        line = QRect(edit->viewport()->mapTo(field, edit->cursorRect().topLeft()), edit->cursorRect().size());
    const int above = field->mapToGlobal(line.topLeft()).y(), below = field->mapToGlobal(line.bottomLeft()).y() + 1;
    const int rows = qMin(4, list->model() ? list->model()->rowCount() : 0), least = qMax(1, list->sizeHintForRow(0)) * rows + 6;
    QRect g = list->geometry();
    if (g.bottom() < bottom && g.top() >= below - 2)
        return;
    if (bottom - below >= qMin(least, g.height()) || bottom - below >= above - area.top()) {
        g = QRect(g.left(), below, g.width(), qMin(g.height(), qMax(20, bottom - below)));
    } else {
        const int h = qMin(g.height(), above - area.top());
        g = QRect(g.left(), above - h, g.width(), h);
    }
    if (g != list->geometry())
        list->setGeometry(g);
}

void setKeyboardForTest(std::function<void()> commit, std::function<bool()> reset)
{
    delete s_words;
    s_words = nullptr;
    if (commit)
        words()->commit = std::move(commit);
    if (reset)
        words()->reset = std::move(reset);
}

} // namespace mobile
} // namespace qb
