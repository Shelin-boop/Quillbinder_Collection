#include "ui/ColorPickButton.h"
#include "ui/AppSettings.h"
#include "core/ItemIcons.h"
#include "ui/ColorPalette.h"

#include <QApplication>
#include <QColorDialog>
#include <QCursor>
#include <QEnterEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPointingDevice>
#include <QScreen>
#include <QTabletEvent>

namespace qb {

QList<QPair<QString, QColor>> ColorPickButton::palette(Kind kind)
{
    // the six fixed colors of the shared palette (ColorPalette.h), in their order of 0.17; 0.95.0: or those chosen in
    // Options > Appearance > Standard Colors (a color that is not the standard one is named by its code)
    const AppSettings &s = AppSettings::instance();
    const QList<QColor> chosen = kind == Highlight ? s.highlightSwatchColors() : s.textSwatchColors();
    const QList<palette::Entry> standard = palette::standard();
    QList<QPair<QString, QColor>> out;
    for (int i = 0; i < standard.size() && i < chosen.size(); ++i)
        out.append({chosen[i] == standard[i].color ? standard[i].name : chosen[i].name(QColor::HexRgb), chosen[i]});
    return out;
}

ColorPickButton::ColorPickButton(Kind kind, QWidget *parent) : QToolButton(parent), m_kind(kind)
{
    setObjectName(kind == TextColor ? QStringLiteral("textColorButton") : QStringLiteral("highlightButton"));
    setAutoRaise(true);
    setFocusPolicy(Qt::NoFocus);
    setToolTip(kind == TextColor ? tr("Text color: the bar shows the color at the cursor or of the selection; click here or rest the mouse for the colors")
                                 : tr("Highlight: the bar shows the highlight at the cursor or of the selection; click here or rest the mouse for the colors"));
    m_color = kind == TextColor ? QColor(214, 39, 40) : QColor(255, 221, 0);
    m_showTimer.setSingleShot(true);
    m_showTimer.setInterval(350);
    m_hideTimer.setSingleShot(true);
    m_hideTimer.setInterval(450);
    connect(&m_showTimer, &QTimer::timeout, this, [this] {
        // (a click that came sooner has opened them already: they stay the click's, and the next click closes them)
        if (!m_popup || !m_popup->isVisible())
            showPopup();
    });
    connect(&m_hideTimer, &QTimer::timeout, this, &ColorPickButton::pointerGone);
    // 0.115.0: a click opens the colors. It applied the color used last, which the bar does not show any more, and a finger
    // had no way to the other colors
    connect(this, &QToolButton::clicked, this, [this] {
        const bool close = m_byClick && m_popup && m_popup->isVisible();
        if (close) {
            hidePopup();
            return;
        }
        showPopup();
        m_byClick = true;
    });
    refreshIcon();
}

void ColorPickButton::setColor(const QColor &c)
{
    if (c == m_color)
        return;
    m_color = c;
    emit colorChanged(c);
}

void ColorPickButton::setShown(Shown what, const QColor &c)
{
    const QColor color = what == Shown::One ? c : QColor();
    if (what == Shown::One && !color.isValid())
        what = Shown::Nothing;
    if (what == m_shown && color == m_shownColor)
        return;
    m_shown = what;
    m_shownColor = color;
    refreshIcon();
}

void ColorPickButton::refreshIcon()
{
    // the symbol with a bar of the color below it (several sizes, the bar keeps its share)
    const QIcon base = icons::action(m_kind == TextColor ? QStringLiteral("format-text-color") : QStringLiteral("draw-highlight"));
    QIcon icon;
    for (int s : {16, 18, 22, 24, 32, 48, 64}) {
        QPixmap pm(s, s);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        const int bar = qMax(3, s / 5);
        base.paint(&p, QRect(0, 0, s, s - bar), Qt::AlignCenter);
        const QRectF br(1, s - bar, s - 2, bar - 0.5);
        // a color; nothing: an empty frame; several colors: a frame with gray stripes. The frame is a middle gray, so that a black
        // bar is seen on a dark format bar and a white one on a light one
        p.setPen(QPen(QColor(128, 128, 128), 0.8));
        p.setBrush(m_shown == Shown::One ? QBrush(m_shownColor) : QBrush(Qt::NoBrush));
        p.drawRect(br);
        if (m_shown == Shown::Several) {
            p.setClipRect(br);
            p.setPen(QPen(QColor(128, 128, 128), 1.2));
            for (qreal x = br.left() - br.height(); x < br.right(); x += 4)
                p.drawLine(QPointF(x, br.bottom()), QPointF(x + br.height(), br.top()));
        }
        p.end();
        icon.addPixmap(pm);
    }
    setIcon(icon);
}

void ColorPickButton::enterEvent(QEnterEvent *e)
{
    QToolButton::enterEvent(e);
    m_hideTimer.stop();
    if (isEnabled())
        m_showTimer.start();
}

void ColorPickButton::changeEvent(QEvent *e)
{
    QToolButton::changeEvent(e);
    // (0.115.0: after a change of the theme the dark symbol stayed on a dark bar until the next start)
    if (e->type() == QEvent::PaletteChange || e->type() == QEvent::StyleChange)
        refreshIcon();
}

void ColorPickButton::leaveEvent(QEvent *e)
{
    QToolButton::leaveEvent(e);
    m_showTimer.stop();
    m_hideTimer.start();
}

void ColorPickButton::mousePressEvent(QMouseEvent *e)
{
    const QPointingDevice *by = e->pointingDevice();
    m_byHand = by && (by->type() == QInputDevice::DeviceType::Stylus || by->type() == QInputDevice::DeviceType::TouchScreen);
    QToolButton::mousePressEvent(e);
}

void ColorPickButton::pointerGone()
{
    // gone only when the mouse is neither on the button nor on the colors
    const QPoint g = QCursor::pos();
    if (rect().contains(mapFromGlobal(g)) || (m_popup && m_popup->isVisible() && m_popup->geometry().contains(g)))
        return;
    // (a pen that lifts passes over what is beside the button: what its tap has opened stays open until the next tap)
    if (m_byClick && m_byHand)
        return;
    hidePopup();
}

void ColorPickButton::showPopup()
{
    if (!isEnabled() || !isVisible())
        return;
    // made anew each time it opens: the label colors of the project may have changed (0.21)
    if (m_popup && !m_popup->isVisible()) {
        m_popup->deleteLater();
        m_popup = nullptr;
    }
    if (!m_popup) {
        m_popup = new ColorPickPopup(this);
        connect(m_popup, &ColorPickPopup::chosen, this, [this](const QColor &c) {
            if (c.isValid()) // ("Automatic" and "No Highlight" take a color away; the one used last stays for the next time)
                setColor(c);
            hidePopup();
            emit applyColor(c);
        });
        connect(m_popup, &ColorPickPopup::otherRequested, this, [this] {
            hidePopup();
            const QColor c = QColorDialog::getColor(m_color.isValid() ? m_color : Qt::black, window(),
                                                    m_kind == TextColor ? tr("Text Color") : tr("Highlight Color"));
            if (!c.isValid())
                return;
            setColor(c);
            emit applyColor(c);
        });
    }
    m_popup->adjustSize();
    QPoint at = mapToGlobal(QPoint(0, height()));
    if (QScreen *scr = screen()) {
        const QRect avail = scr->availableGeometry();
        at.setX(qMax(avail.left(), qMin(at.x(), avail.right() - m_popup->width())));
    }
    m_popup->move(at);
    m_popup->show();
    m_popup->raise();
    m_byClick = false;
    qApp->removeEventFilter(this);
    qApp->installEventFilter(this);
}

bool ColorPickButton::eventFilter(QObject *o, QEvent *e)
{
    if (!m_popup || !m_popup->isVisible())
        return QToolButton::eventFilter(o, e);
    const QEvent::Type t = e->type();
    if (t == QEvent::MouseButtonPress || t == QEvent::TouchBegin || t == QEvent::TabletPress) {
        const auto *w = qobject_cast<QWidget *>(o);
        // (a pen's press goes on from the button to the bar behind it: the place counts, or the second tap would open the colors again)
        const auto *pen = t == QEvent::TabletPress ? static_cast<QTabletEvent *>(e) : nullptr;
        const bool onButton = pen && rect().contains(mapFromGlobal(pen->globalPosition().toPoint()));
        if (w && w != this && !onButton && w != m_popup && !m_popup->isAncestorOf(w))
            hidePopup();
    } else if (t == QEvent::InputMethod && qobject_cast<QWidget *>(o)) {
        // writing on with an on-screen keyboard or an input method, which send words and no keys
        const auto *words = static_cast<QInputMethodEvent *>(e);
        if (!words->commitString().isEmpty() || !words->preeditString().isEmpty())
            hidePopup();
    } else if (t == QEvent::KeyPress && qobject_cast<QWidget *>(o)) {
        hidePopup();
        if (static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape)
            return true; // (it closed the colors, nothing else)
    }
    return QToolButton::eventFilter(o, e);
}

void ColorPickButton::hidePopup()
{
    m_showTimer.stop();
    m_byClick = false;
    qApp->removeEventFilter(this);
    if (m_popup)
        m_popup->hide();
}

// ------------------------------------------------------------------ popup

// the size of one color: on a tablet a finger has to hit it
#ifdef Q_OS_ANDROID
static constexpr int kSwatch = 30, kPerRow = 14;
#else
static constexpr int kSwatch = 18, kPerRow = 24;
#endif

ColorPickPopup::ColorPickPopup(ColorPickButton *owner)
    // a tool tip window: it takes no keyboard focus, so the selection in the text stays
    : QFrame(owner, Qt::ToolTip | Qt::FramelessWindowHint), m_owner(owner)
{
    setObjectName(owner->kind() == ColorPickButton::TextColor ? QStringLiteral("textColorPopup") : QStringLiteral("highlightPopup"));
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFrameShape(QFrame::StyledPanel);
    setAutoFillBackground(true);
    // Row 1: the six fixed colors, "Automatic" / "No Highlight" and "...";
    // the rows below it (0.21, the shared palette): the colors of the project's labels.
    auto *grid = new QGridLayout(this);
    grid->setContentsMargins(4, 4, 4, 4);
    grid->setSpacing(3);
    auto *lay = new QHBoxLayout;
    lay->setSpacing(3);
    grid->addLayout(lay, 0, 0);
    auto button = [&](const QString &name, const QColor &c, QHBoxLayout *row) {
        auto *b = new QToolButton(this);
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolTip(name);
        b->setObjectName(QStringLiteral("swatch_") + name);
        b->setIcon(palette::swatch(c, kSwatch));
        b->setIconSize(QSize(kSwatch, kSwatch));
        connect(b, &QToolButton::clicked, this, [this, c] { emit chosen(c); });
        row->addWidget(b);
        return b;
    };
    auto swatch = [&](const QString &name, const QColor &c, QHBoxLayout *row) { m_swatches << button(name, c, row); };
    if (owner->color().isValid()) { // 0.115.0: the color used last comes first, with a line behind it
        m_last = button(tr("Used last"), owner->color(), lay);
        m_last->setObjectName(QStringLiteral("swatch_last"));
        auto *line = new QFrame(this);
        line->setFrameShape(QFrame::VLine);
        line->setFrameShadow(QFrame::Sunken);
        lay->addWidget(line);
    }
    for (const auto &e : ColorPickButton::palette(owner->kind()))
        swatch(e.first, e.second, lay);
    swatch(owner->kind() == ColorPickButton::TextColor ? tr("Automatic") : tr("No Highlight"), QColor(), lay);
    auto *other = new QToolButton(this);
    other->setText(tr("..."));
    other->setToolTip(tr("Other color..."));
    other->setAutoRaise(true);
    other->setFocusPolicy(Qt::NoFocus);
    other->setObjectName(QStringLiteral("swatch_other"));
    other->setMinimumSize(kSwatch + 6, kSwatch + 6);
    connect(other, &QToolButton::clicked, this, &ColorPickPopup::otherRequested);
    lay->addWidget(other);
    lay->addStretch(1);
    // the label colors are read each time the popup is made (labels can change)
    const QList<palette::Entry> fromLabels = palette::labels(nullptr);
    for (int i = 0; i < fromLabels.size(); i += kPerRow) {
        auto *row = new QHBoxLayout;
        row->setSpacing(3);
        for (const palette::Entry &e : fromLabels.mid(i, kPerRow))
            swatch(e.name, e.color, row);
        row->addStretch(1);
        grid->addLayout(row, 1 + i / kPerRow, 0);
    }
}

void ColorPickPopup::enterEvent(QEnterEvent *e)
{
    QFrame::enterEvent(e);
}

void ColorPickPopup::leaveEvent(QEvent *e)
{
    QFrame::leaveEvent(e);
    // the button decides (the mouse may be on its way back to it)
    QTimer::singleShot(450, m_owner, [o = QPointer<ColorPickButton>(m_owner)] {
        if (o)
            o->pointerGone();
    });
}

} // namespace qb
