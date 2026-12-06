#pragma once
// The program's own last copy (Android): the system's clipboard of a tablet keeps only plain text and HTML (Qt for Android
// hands it nothing else), so what the program copied lost its own formats on the way: a text its RTF (pictures, tables,
// figures), a mind map its notes and lines. The program keeps its last copy and pastes that one while the clipboard still
// holds its text; anything another app copied has other text and is pasted as it comes. Elsewhere both do nothing.
class QMimeData;

namespace qb {
namespace ownclip {

// a copy of what the program puts on the clipboard (Android)
void keep(const QMimeData *md);
// what to paste: the own copy when the clipboard's text is still its text (Android), else `source`; `atPaste` writes a line
// to the log about it
const QMimeData *with(const QMimeData *source, bool atPaste = false);

} // namespace ownclip
} // namespace qb
