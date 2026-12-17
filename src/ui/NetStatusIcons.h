#pragma once
// 1.0 (card N4, item 164): Live Sync's status icons, in the binder's footer beside the Live Sync button (with the binder
// hidden at the left of the first editor's footer, in composition mode at the bottom left; item 177). Four small marks, each with a shape of its own and a color (never the color
// alone), and a tooltip that says it in words:
//   1. Online / Offline: online at the sync server (over the internet), or not (sync over the internet off, or the server
//      not reached)
//   2. Local / WAN: the open project's connection runs in the local network or over the internet
//   3. Host / Client: this device hosts the open project, or works on a copy of the host's
//   4. Connected / Not connected / Data transfer (the arrows move while changes are under way)
// Shown while Live Sync is on (with it off the program shows no mark of it); 2 to 4 only for a shared project. The state
// comes from the Live Sync control of this program, or, in a window of another program process of this device, from the
// service's W_NET messages (ServiceClient::netState).
#include "ui/LiveSyncControl.h"

#include <QPointer>
#include <QWidget>
#include <functional>

class QTimer;

namespace qb {

class NetStatusIcons : public QWidget
{
    Q_OBJECT
public:
    explicit NetStatusIcons(QWidget *parent = nullptr);
    // where the state comes from (default: liveSyncControl().netState(uuid) of the project set below)
    void setSource(std::function<livesync::LiveSyncControl::NetState()> source);
    void setProjectUuid(const QString &uuid);
    // shown at all (the first editor's only); it is shown while Live Sync is on
    void setAllowed(bool on);
    QString projectUuid() const { return m_uuid; }
    // read the state again (the signals of the control call it; a window of another process calls it on W_NET)
    void refresh();
    livesync::LiveSyncControl::NetState state() const { return m_state; }
    // the tooltip of each mark (0 to 3), in words; "" for a mark that is not shown
    QString tipOf(int mark) const;
    int markCount() const;
    QSize sizeHint() const override;
    // a dark field behind the marks (composition mode)
    void setBackdrop(bool on);

signals:
    void sizeChanged(); // other marks are shown than before

protected:
    void paintEvent(QPaintEvent *e) override;
    bool event(QEvent *e) override;

private:
    int markAt(const QPoint &pos) const;
    void follow();
    std::function<livesync::LiveSyncControl::NetState()> m_source;
    livesync::LiveSyncControl::NetState m_state;
    QString m_uuid;
    bool m_allowed = true;
    bool m_backdrop = false;
    int m_shown = -1;
    QPointer<livesync::LiveSyncControl> m_control; // the one the icons hear
    QTimer *m_anim = nullptr;
    int m_phase = 0;
};

} // namespace qb
