#pragma once
// The text color and highlight buttons of the format bar (0.17). 0.115.0: the bar under the symbol shows the color of the
// text at the cursor or of the selection, as the other fields of the format bar do (before, it showed the color that the next
// click would apply, so black text without a highlight stood beside a green bar). A click on the button, or resting the mouse
// on it, opens a small window with the colors below it: the one used last, red, blue, yellow, green, white, black, "none" and
// "other"; a click there applies the color to the selected text, or to the text typed next.

#include <QColor>
#include <QFrame>
#include <QPointer>
#include <QTimer>
#include <QToolButton>

namespace qb {

class ColorPickPopup;

class ColorPickButton : public QToolButton
{
    Q_OBJECT
public:
    enum Kind { TextColor, Highlight };
    ColorPickButton(Kind kind, QWidget *parent = nullptr);
    Kind kind() const { return m_kind; }
    // the color used last: the first one in the window
    QColor color() const { return m_color; }
    void setColor(const QColor &c);         // (not applied)
    // what the bar shows: a color, nothing (no highlight, or no text there) or several colors at once
    enum class Shown { Nothing, One, Several };
    Shown shown() const { return m_shown; }
    QColor shownColor() const { return m_shownColor; }  // valid with Shown::One only
    void setShown(Shown what, const QColor &c = QColor());
    ColorPickPopup *popup() const { return m_popup; }
    void showPopup();
    void hidePopup();
    void pointerGone();                     // closes the colors, unless the mouse is on them or on the button, or a tap opened them
    // the six colors of the popup (0.95.0: File > Options > Appearance > Standard Colors; the standard ones at first)
    static QList<QPair<QString, QColor>> palette(Kind kind = TextColor);

signals:
    void applyColor(const QColor &c);       // invalid: automatic text color / no highlight
    void colorChanged(const QColor &c);

protected:
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void changeEvent(QEvent *e) override;              // another theme: the symbol gets its color
    bool eventFilter(QObject *o, QEvent *e) override;  // a press or a key elsewhere closes the window (a finger has no "leave")

private:
    void refreshIcon();
    Kind m_kind;
    QColor m_color;
    Shown m_shown = Shown::Nothing;
    QColor m_shownColor;
    bool m_byClick = false;                 // the window was opened by a click: the next click closes it
    bool m_byHand = false;                  // ... with a pen or a finger
    QPointer<ColorPickPopup> m_popup;
    QTimer m_showTimer, m_hideTimer;
};

class ColorPickPopup : public QFrame
{
    Q_OBJECT
public:
    explicit ColorPickPopup(ColorPickButton *owner);
    QList<QToolButton *> swatches() const { return m_swatches; }
    QToolButton *lastUsed() const { return m_last; }   // 0.115.0: the color used last, in front of the others

signals:
    void chosen(const QColor &c);
    void otherRequested();

protected:
    void leaveEvent(QEvent *e) override;
    void enterEvent(QEnterEvent *e) override;

private:
    ColorPickButton *m_owner;
    QList<QToolButton *> m_swatches;
    QToolButton *m_last = nullptr;
};

} // namespace qb
