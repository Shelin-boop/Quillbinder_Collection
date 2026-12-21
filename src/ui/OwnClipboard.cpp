#include "ui/OwnClipboard.h"

#include <QMimeData>
#include <QString>
#include <QStringList>
#include <QDebug>

namespace qb {
namespace ownclip {

void keep(const QMimeData *) {}
const QMimeData *with(const QMimeData *source, bool) { return source; }

} // namespace ownclip
} // namespace qb
