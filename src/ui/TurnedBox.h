#pragma once
// 0.106.0 (item 254): wide boxes on a toolbar that stands upright (a side bar, ui/SideBar.h). Qt turns a toolbar, but not a
// box inside it: a combo box, a text field or a spin box keeps its width and would make the side bar as wide as itself. So
// an upright toolbar shows a narrow stand-in in each marked box's place (GripBar swaps them when the toolbar turns):
//
//  - a list (a combo box, or a button with a menu: Status, Style, Font, line spacing, the Profiles bar's button): a button
//    with the box's value written from top to bottom and a small arrow; a click opens the same list (the combo box's items,
//    or the button's menu, or a menu the window fills, as for the Style box), and a choice does what the box's choice does;
//  - a label (the Profiles bar's "Profile:"): its text from top to bottom;
//  - a field one types into (Quick search, the font size): an icon that opens the field in a small popup beside it.
#include <QIcon>
#include <QPointer>
#include <QToolButton>

#include <functional>

class QLabel;
class QMenu;

namespace qb {
namespace turned {

enum class Kind { None, List, Label, Field };

// fill: a menu of the window's own for the list (empty: the combo box's items, or the button's menu)
void markList(QWidget *box, std::function<void(QMenu *)> fill = {});
void markLabel(QLabel *label);
// makeField: the field in the popup (its parent is the popup), wired by the window to the box it stands for
void markField(QWidget *box, const QIcon &icon, std::function<QWidget *(QWidget *popup)> makeField);
Kind kindOf(const QWidget *box);

// the stand-in for a marked box (nullptr for a box that is not marked)
QWidget *makeStandIn(QWidget *box);

} // namespace turned

class TurnedButton : public QToolButton
{
    Q_OBJECT
public:
    explicit TurnedButton(QWidget *box, QWidget *parent = nullptr);
    QWidget *box() const { return m_box; }
    turned::Kind kind() const { return m_kind; }
    // the text written from top to bottom (empty for a field: it shows its icon)
    QString turnedText() const;
    void refresh();
    // what a click does, also for the checks: the list's menu, or the field's popup (returned while it is open)
    QWidget *openPopup();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    QPointer<QWidget> m_box;
    turned::Kind m_kind;
    QPointer<QWidget> m_popup;
};

} // namespace qb
