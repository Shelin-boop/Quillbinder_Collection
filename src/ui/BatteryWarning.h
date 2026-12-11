#pragma once
// 0.104.0 (item 233): the warning when an AI function starts while the computer runs on battery, or when the computer is unplugged
// while an AI model is loaded. It comes once each time the computer goes on battery (not again until it was plugged in and unplugged
// again), as a window that does not stop the work, with two buttons: Energy-Saving Mode (smallest models, no graphics card, until the
// computer is plugged in again: core/Power.h) and Continue. Computers without a battery never see it; Android shows none (there the
// mode is on by itself on battery).
// Object names: batteryWarning, batterySaving, batteryContinue.
#include <QMessageBox>
#include <QObject>
#include <QPointer>

class QWidget;

namespace qb {

class BatteryWarning : public QObject
{
    Q_OBJECT
public:
    explicit BatteryWarning(QWidget *window);
    // the warning shown now (null: none); the checks press its buttons
    QMessageBox *box() const { return m_box; }
    // looks whether the warning is due: `unplugged` true when the computer just went on battery (checks call it directly)
    void consider(bool unplugged);

private:
    void show(bool unplugged);
    QWidget *m_window = nullptr;
    QPointer<QMessageBox> m_box;
};

} // namespace qb
