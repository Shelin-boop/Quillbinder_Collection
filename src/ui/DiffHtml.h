#pragma once
// Two versions of a text as one, with what differs marked: blue and underlined is only in the newer one, red and struck through only in the
// older one. For the snapshots in the inspector, and for what was changed on two devices (0.111.0).
#include "core/Snapshots.h"

namespace qb {

// around: so many characters of what is the same stay before and after a change (whole paragraphs, at least one); "[...]" stands for
// the rest. Less than 0: everything.
QString diffHtml(const QList<DiffOp> &ops, int around = -1);

} // namespace qb
