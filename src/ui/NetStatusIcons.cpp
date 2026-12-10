// Live Sync's status icons: see NetStatusIcons.h.
#include "ui/NetStatusIcons.h"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QToolTip>

namespace qb {

using livesync::LiveSyncControl;
using livesync::liveSyncControl;

namespace {
constexpr int kMark = 16; // one mark's square, at 1x
constexpr int kGap = 5;
const QColor kGreen(0x2e, 0x9d, 0x4f), kRed(0xc0, 0x39, 0x2b), kBlue(0x2d, 0x7d, 0xd2), kViolet(0x8e, 0x44, 0xad),
    kAmber(0xc9, 0x8a, 0x00), kTeal(0x13, 0x8d, 0x90);
} // namespace

NetStatusIcons::NetStatusIcons(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("netStatusIcons"));
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setAttribute(Qt::WA_Hover);
    m_anim = new QTimer(this);
    m_anim->setInterval(180);
    connect(m_anim, &QTimer::timeout, this, [this] {
        m_phase = (m_phase + 1) % 4;
        update();
    });
    refresh();
}

// The program's control can be set after these icons were made (a window's editor is built before Live Sync's part of the
// window): the icons then hear the new one, not the stand-in that was there first (item 177).
void NetStatusIcons::follow()
{
    LiveSyncControl &c = liveSyncControl();
    if (m_control == &c)
        return;
    if (m_control) {
        disconnect(m_control, nullptr, this, nullptr);
        disconnect(m_control->model(), nullptr, this, nullptr);
    }
    m_control = &c;
    connect(&c, &LiveSyncControl::netChanged, this, &NetStatusIcons::refresh);
    connect(&c, &LiveSyncControl::enabledChanged, this, &NetStatusIcons::refresh);
    connect(&c, &LiveSyncControl::wanChanged, this, &NetStatusIcons::refresh);
    connect(c.model(), &collab::StatusModel::projectChanged, this, &NetStatusIcons::refresh);
    connect(c.model(), &collab::StatusModel::projectsChanged, this, &NetStatusIcons::refresh);
}

void NetStatusIcons::setBackdrop(bool on)
{
    m_backdrop = on;
    update();
}

void NetStatusIcons::setSource(std::function<LiveSyncControl::NetState()> source)
{
    m_source = std::move(source);
    refresh();
}

void NetStatusIcons::setProjectUuid(const QString &uuid)
{
    m_uuid = uuid;
    refresh();
}

void NetStatusIcons::setAllowed(bool on)
{
    m_allowed = on;
    refresh();
}

void NetStatusIcons::refresh()
{
    follow();
    m_state = m_source ? m_source() : liveSyncControl().netState(m_uuid);
    if (m_state.transfer && !m_anim->isActive())
        m_anim->start();
    else if (!m_state.transfer && m_anim->isActive())
        m_anim->stop();
    if (parentWidget())
        setVisible(m_allowed && m_state.on);
    setAccessibleName(tr("Live Sync status"));
    QStringList all;
    for (int i = 0; i < markCount(); ++i)
        all << tipOf(i);
    setAccessibleDescription(all.join(QLatin1Char(' ')));
    updateGeometry();
    update();
    const int shown = isHidden() ? 0 : markCount();
    if (shown != m_shown) {
        m_shown = shown;
        emit sizeChanged();
    }
}

int NetStatusIcons::markCount() const
{
    if (!m_state.on)
        return 0;
    return m_state.host || m_state.client ? 4 : 1;
}

QSize NetStatusIcons::sizeHint() const
{
    const int n = qMax(1, markCount());
    return QSize(n * kMark + (n - 1) * kGap + 4, kMark + 4);
}

QString NetStatusIcons::tipOf(int mark) const
{
    if (mark < 0 || mark >= markCount())
        return QString();
    const LiveSyncControl::NetState &s = m_state;
    switch (mark) {
    case 0:
        if (!s.wan)
            return tr("Offline: sync over the internet is off (File > Options > Live Sync). The local network works as before.");
        if (s.online)
            return s.server.isEmpty() ? tr("Online at the sync server: sync over the internet works.")
                                      : tr("Online at the sync server (%1): sync over the internet works.").arg(s.server);
        return s.server.isEmpty() ? tr("Offline: no sync server is chosen (File > Options > Live Sync).")
                                  : tr("Offline: this device is not online at the sync server (%1) now.").arg(s.server);
    case 1:
        if (!s.connected)
            return tr("No connection now, neither in the local network nor over the internet.");
        return s.overWan ? tr("WAN: the connection runs over the internet, directly between the devices.")
                         : tr("Local: the connection runs in the local network.");
    case 2:
        if (s.host)
            return s.peers == 1 ? tr("Host: this device hosts the project; 1 other device is connected.")
                                : tr("Host: this device hosts the project; %1 other devices are connected.").arg(s.peers);
        return tr("Client: this device works on a copy of the host's project.");
    default:
        if (s.transfer)
            return tr("Data transfer: changes are on their way.");
        if (s.connected)
            return tr("Connected: the project is up to date with the other devices.");
        return s.host ? tr("Not connected: no other device is connected now.")
                      : tr("Not connected: what you write is kept on this device and sent when the host can be reached.");
    }
}

int NetStatusIcons::markAt(const QPoint &pos) const
{
    for (int i = 0; i < markCount(); ++i)
        if (QRect(2 + i * (kMark + kGap), 2, kMark, kMark).adjusted(-2, -2, 2, 2).contains(pos))
            return i;
    return -1;
}

bool NetStatusIcons::event(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        auto *h = static_cast<QHelpEvent *>(e);
        const int m = markAt(h->pos());
        if (m >= 0)
            QToolTip::showText(h->globalPos(), tipOf(m), this, QRect(2 + m * (kMark + kGap), 2, kMark, kMark));
        else
            QToolTip::hideText();
        return true;
    }
    if (e->type() == QEvent::MouseButtonPress) { // (a tablet: a tap shows the same words)
        auto *me = static_cast<QMouseEvent *>(e);
        const int m = markAt(me->position().toPoint());
        if (m >= 0)
            QToolTip::showText(me->globalPosition().toPoint(), tipOf(m), this);
        return true;
    }
    return QWidget::event(e);
}

void NetStatusIcons::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_backdrop) { // (over the writer's own background in composition mode)
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(20, 22, 26, 200));
        p.drawRoundedRect(rect(), 5, 5);
    }
    const QColor grey = palette().color(QPalette::Disabled, QPalette::WindowText);
    const LiveSyncControl::NetState &s = m_state;
    auto pen = [&](const QColor &c, qreal w = 1.6) {
        p.setPen(QPen(c, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
    };
    for (int i = 0; i < markCount(); ++i) {
        const QRectF r(2 + i * (kMark + kGap), 2, kMark, kMark);
        const QPointF c = r.center();
        switch (i) {
        case 0: // Online: a filled dot in a ring; Offline: an empty ring, struck through
            if (s.wan && s.online) {
                pen(kGreen);
                p.drawEllipse(r.adjusted(1.5, 1.5, -1.5, -1.5));
                p.setBrush(kGreen);
                p.drawEllipse(c, 3.2, 3.2);
            } else {
                pen(grey);
                p.drawEllipse(r.adjusted(1.5, 1.5, -1.5, -1.5));
                p.drawLine(QPointF(r.left() + 3, r.bottom() - 3), QPointF(r.right() - 3, r.top() + 3));
            }
            break;
        case 1: { // Local: a house; WAN: a globe
            const QColor col = !s.connected ? grey : s.overWan ? kViolet : kBlue;
            pen(col);
            if (s.overWan && s.connected) {
                p.drawEllipse(r.adjusted(1.5, 1.5, -1.5, -1.5));
                p.drawEllipse(QRectF(c.x() - 3, r.top() + 1.5, 6, r.height() - 3));
                p.drawLine(QPointF(r.left() + 1.5, c.y()), QPointF(r.right() - 1.5, c.y()));
            } else {
                QPainterPath house;
                house.moveTo(r.left() + 2, c.y());
                house.lineTo(c.x(), r.top() + 2);
                house.lineTo(r.right() - 2, c.y());
                p.drawPath(house);
                p.drawRect(QRectF(r.left() + 4, c.y(), r.width() - 8, r.bottom() - 2 - c.y()));
            }
            break;
        }
        case 2: // Host: a hub with three spokes; Client: one dot tied to a ring
            if (s.host) {
                pen(kAmber);
                const QPointF ends[3] = {QPointF(c.x(), r.top() + 2), QPointF(r.left() + 2.5, r.bottom() - 3), QPointF(r.right() - 2.5, r.bottom() - 3)};
                for (const QPointF &e : ends) {
                    p.drawLine(c, e);
                    p.drawEllipse(e, 1.6, 1.6);
                }
                p.setBrush(kAmber);
                p.drawEllipse(c, 3, 3);
            } else {
                pen(kTeal);
                p.drawEllipse(QPointF(r.right() - 5, r.top() + 5), 3.5, 3.5);
                p.drawLine(QPointF(r.left() + 4, r.bottom() - 4), QPointF(r.right() - 7.5, r.top() + 7.5));
                p.setBrush(kTeal);
                p.drawEllipse(QPointF(r.left() + 4, r.bottom() - 4), 2.4, 2.4);
            }
            break;
        default: // Connected: two linked rings; Not connected: the rings apart; Transfer: an arrow up and an arrow down
            if (s.transfer) {
                const QColor on = kBlue, off = kBlue.lighter(160);
                auto arrow = [&](qreal x, bool up, const QColor &col) {
                    pen(col, 1.8);
                    const qreal top = r.top() + 2, bottom = r.bottom() - 2;
                    p.drawLine(QPointF(x, top), QPointF(x, bottom));
                    const qreal tip = up ? top : bottom, back = up ? top + 4 : bottom - 4;
                    p.drawLine(QPointF(x, tip), QPointF(x - 3, back));
                    p.drawLine(QPointF(x, tip), QPointF(x + 3, back));
                };
                arrow(r.left() + 5, true, m_phase % 2 ? on : off);
                arrow(r.right() - 5, false, m_phase % 2 ? off : on);
            } else if (s.connected) {
                pen(kGreen, 1.8);
                p.drawEllipse(QRectF(r.left() + 1.5, c.y() - 3.5, 8, 7));
                p.drawEllipse(QRectF(r.right() - 9.5, c.y() - 3.5, 8, 7));
            } else {
                pen(kRed, 1.8);
                p.drawArc(QRectF(r.left() + 0.5, c.y() - 3.5, 7, 7), 90 * 16, 180 * 16);
                p.drawArc(QRectF(r.right() - 7.5, c.y() - 3.5, 7, 7), -90 * 16, 180 * 16);
                p.drawLine(QPointF(c.x() - 1.5, r.top() + 2), QPointF(c.x() - 0.5, r.top() + 5));
                p.drawLine(QPointF(c.x() + 1.5, r.bottom() - 2), QPointF(c.x() + 0.5, r.bottom() - 5));
            }
            break;
        }
    }
}

} // namespace qb
