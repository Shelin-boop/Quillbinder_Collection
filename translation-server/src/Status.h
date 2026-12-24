#pragma once
// What the server is doing, in one picture and one line: the same in the taskbar's symbol, in the window and in its icon.
#include <QIcon>
#include <QString>

namespace qbts {

enum class Status {
    Off,        // gray: no device can reach it
    Setup,      // yellow: on, but something is missing (no model, for instance)
    On,         // green: ready
    Working,    // blue, blinking: a text is being translated
    Problem,    // red
};

// step: 0 or 1, the two pictures of "Working" that take turns
QIcon statusIcon(Status status, int step = 0);
QColor statusColor(Status status, int step = 0);

} // namespace qbts
