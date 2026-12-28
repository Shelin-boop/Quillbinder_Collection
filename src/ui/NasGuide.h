#pragma once
// Help > NAS Server and Encryption Guide (0.112.0): docs/nas-guide.md in the program's language, in a window like the manual's (contents
// list, search). Its text has links of its own that hand out the files the guide talks about, so that nobody has to look for them:
//   qb-copy:compose, qb-save:compose   the text for the Docker app of a NAS (nas-server/compose.yaml, in German compose-de.yaml)
//   qb-copy:sketch, qb-save:sketch     the program of the token (nas-server/token/quillbinder-token/quillbinder-token.ino)
// The files are resources made from these very files, so the guide always hands out what belongs to this version.
#include <QString>

class QWidget;

namespace qb {
class ManualWindow;

namespace nasguide {

// Opens the guide, or shows its window again
ManualWindow *show(QWidget *parent);
// "compose" or "sketch": the text as the guide hands it out, and the name of its file; empty for anything else
QString text(const QString &what);
QString fileName(const QString &what);

} // namespace nasguide
} // namespace qb
