#include "ui/WinKeys.h"

#include <QCoreApplication>
#include <QKeyEvent>
#include <QObject>


namespace qb {
namespace winkeys {


void install(QObject *) {}

QString typedWithCtrlAlt(quint32, quint32, bool, quintptr) { return QString(); }


} // namespace winkeys
} // namespace qb
