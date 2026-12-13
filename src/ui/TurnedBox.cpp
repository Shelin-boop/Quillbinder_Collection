#include "ui/TurnedBox.h"

#include <QApplication>
#include <QComboBox>
#include <QFrame>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QScreen>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QVBoxLayout>

namespace qb {
namespace turned {

namespace {
struct Info
{
    Kind kind = Kind::None;
    std::function<void(QMenu *)> fill;
    QIcon icon;
    std::function<QWidget *(QWidget *)> makeField;
};

QHash<const QWidget *, Info> &marks()
{
    static QHash<const QWidget *, Info> m;
    return m;
}

void mark(QWidget *box, Info info)
{
    if (!box)
        return;
    const bool known = marks().contains(box);
    marks().insert(box, std::move(info));
    box->setProperty("qbTurns", true);
    if (!known)
        QObject::connect(box, &QObject::destroyed, [box] { marks().remove(box); });
}
} // namespace

void markList(QWidget *box, std::function<void(QMenu *)> fill) { mark(box, Info{Kind::List, std::move(fill), QIcon(), {}}); }

void markLabel(QLabel *label) { mark(label, Info{Kind::Label, {}, QIcon(), {}}); }

void markField(QWidget *box, const QIcon &icon, std::function<QWidget *(QWidget *)> makeField)
{
    mark(box, Info{Kind::Field, {}, icon, std::move(makeField)});
}

Kind kindOf(const QWidget *box) { return box && marks().contains(box) ? marks().value(box).kind : Kind::None; }

QWidget *makeStandIn(QWidget *box)
{
    if (kindOf(box) == Kind::None)
        return nullptr;
    return new TurnedButton(box);
}

} // namespace turned

TurnedButton::TurnedButton(QWidget *box, QWidget *parent) : QToolButton(parent), m_box(box), m_kind(turned::kindOf(box))
{
    setObjectName(box && !box->objectName().isEmpty() ? box->objectName() + QStringLiteral("Turned") : QStringLiteral("turnedBox"));
    setAutoRaise(true);
    setFocusPolicy(Qt::NoFocus);
    if (box)
        setToolTip(box->toolTip());
    if (m_kind == turned::Kind::Field) {
        setIcon(turned::marks().value(box).icon);
        if (auto *le = qobject_cast<QLineEdit *>(box); le && toolTip().isEmpty())
            setToolTip(le->placeholderText());
    }
    if (auto *combo = qobject_cast<QComboBox *>(box))
        connect(combo, &QComboBox::currentTextChanged, this, [this] { refresh(); });
    if (box) {
        box->installEventFilter(this); // (grayed with the box: no project, no text)
        setEnabled(box->isEnabled());
    }
    if (m_kind != turned::Kind::Label)
        connect(this, &QToolButton::clicked, this, [this] { openPopup(); });
}

QString TurnedButton::turnedText() const
{
    if (!m_box)
        return QString();
    QString t;
    if (auto *combo = qobject_cast<QComboBox *>(m_box.data()))
        t = combo->currentText();
    else if (auto *button = qobject_cast<QToolButton *>(m_box.data()))
        t = button->text();
    else if (auto *label = qobject_cast<QLabel *>(m_box.data()))
        t = label->text();
    t.remove(QLatin1Char('&'));
    if (m_kind == turned::Kind::List)
        t += QStringLiteral(" ▾");
    return m_kind == turned::Kind::Field ? QString() : t.trimmed();
}

void TurnedButton::refresh()
{
    if (m_box)
        setEnabled(m_box->isEnabled());
    updateGeometry();
    update();
}

bool TurnedButton::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_box && (e->type() == QEvent::EnabledChange || e->type() == QEvent::ToolTipChange)) {
        setEnabled(m_box->isEnabled());
        if (m_kind != turned::Kind::Field || toolTip().isEmpty())
            setToolTip(m_box->toolTip());
        update();
    }
    return QToolButton::eventFilter(o, e);
}

QSize TurnedButton::sizeHint() const
{
    if (m_kind == turned::Kind::Field)
        return QToolButton::sizeHint();
    const QFontMetrics fm(font());
    return QSize(fm.height() + 10, fm.horizontalAdvance(turnedText()) + 14);
}

void TurnedButton::paintEvent(QPaintEvent *e)
{
    if (m_kind == turned::Kind::Field) {
        QToolButton::paintEvent(e);
        return;
    }
    QStylePainter p(this);
    QStyleOptionToolButton opt;
    initStyleOption(&opt);
    opt.text.clear();
    opt.icon = QIcon();
    if (m_kind == turned::Kind::Label)
        opt.state &= ~(QStyle::State_MouseOver | QStyle::State_Sunken | QStyle::State_On);
    p.drawComplexControl(QStyle::CC_ToolButton, opt);
    // the text from top to bottom: turned a quarter clockwise
    p.translate(width(), 0);
    p.rotate(90);
    p.setPen(palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::ButtonText));
    p.drawText(QRect(0, 0, height(), width()), Qt::AlignCenter, turnedText());
}

QWidget *TurnedButton::openPopup()
{
    if (!m_box)
        return nullptr;
    // beside the button, on the side with more room
    const QRect screen = (window() && window()->screen() ? window()->screen() : QGuiApplication::primaryScreen())->availableGeometry();
    const QPoint right = mapToGlobal(QPoint(width(), 0));
    const bool toLeft = mapToGlobal(rect().center()).x() > screen.center().x();
    auto place = [&](QWidget *w) {
        const QSize sz = w->sizeHint();
        const QPoint at = toLeft ? mapToGlobal(QPoint(-sz.width(), 0)) : right;
        return QPoint(qBound(screen.left(), at.x(), qMax(screen.left(), screen.right() - sz.width())),
                      qBound(screen.top(), at.y(), qMax(screen.top(), screen.bottom() - sz.height())));
    };
    if (m_kind == turned::Kind::List) {
        const turned::Info info = turned::marks().value(m_box);
        if (auto *button = qobject_cast<QToolButton *>(m_box.data()); button && button->menu() && !info.fill) {
            QMenu *menu = button->menu();
            menu->popup(place(menu));
            m_popup = menu;
            return menu;
        }
        auto *menu = new QMenu(this);
        menu->setObjectName(QStringLiteral("turnedMenu"));
        menu->setAttribute(Qt::WA_DeleteOnClose);
        if (info.fill) {
            info.fill(menu);
        } else if (auto *combo = qobject_cast<QComboBox *>(m_box.data())) {
            for (int i = 0; i < combo->count(); ++i) {
                if (combo->itemData(i, Qt::AccessibleDescriptionRole).toString() == QLatin1String("separator")) {
                    menu->addSeparator();
                    continue;
                }
                QAction *ac = menu->addAction(combo->itemIcon(i), combo->itemText(i));
                ac->setCheckable(true);
                ac->setChecked(i == combo->currentIndex());
                QPointer<QComboBox> c = combo;
                connect(ac, &QAction::triggered, this, [c, i] {
                    if (!c)
                        return;
                    // what a choice in the box does: the box takes it, and its signals of a choice follow
                    c->setCurrentIndex(i);
                    Q_EMIT c->activated(i);
                    Q_EMIT c->textActivated(c->itemText(i));
                });
            }
        }
        menu->popup(place(menu));
        m_popup = menu;
        return menu;
    }
    if (m_kind == turned::Kind::Field) {
        const turned::Info info = turned::marks().value(m_box);
        if (!info.makeField)
            return nullptr;
        auto *popup = new QFrame(this, Qt::Popup);
        popup->setObjectName(QStringLiteral("turnedFieldPopup"));
        popup->setAttribute(Qt::WA_DeleteOnClose);
        popup->setFrameShape(QFrame::StyledPanel);
        auto *lay = new QVBoxLayout(popup);
        lay->setContentsMargins(6, 6, 6, 6);
        QWidget *field = info.makeField(popup);
        if (!field) {
            delete popup;
            return nullptr;
        }
        lay->addWidget(field);
        popup->adjustSize();
        popup->move(place(popup));
        popup->show();
        field->setFocus(Qt::PopupFocusReason);
        m_popup = popup;
        return popup;
    }
    return nullptr;
}

} // namespace qb
