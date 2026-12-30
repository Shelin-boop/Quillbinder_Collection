#pragma once
// The old version of a project that is changed over to keys of its own (0.113.0, ui/ChangeOver.h): a complete copy of its folder, put aside before the
// first file is encrypted anew. It is encrypted as it was, and opens with the key of before. A Quillbinder server keeps one of its own copy as well.
#include <QString>

#include <functional>

namespace qb {
namespace oldversion {

// Copies the folder, file by file as the bytes are, reads every copy back and compares it. What changes meanwhile (another device's text that comes in) is
// copied once more, until nothing changed during the whole look. The copy gets its name only when it is complete. Left out: what belongs to Live Sync (the
// copy is not shared), and who has the project open. progress(done, total): false stops it. False with *error: there is no copy then.
// No key is needed, and nothing of the program's state is touched: it may run in a thread of its own.
bool putAside(const QString &folder, const QString &copy, const std::function<bool(int done, int total)> &progress, QString *error);
// Where the copy goes: beside the project, "<name> (old version <day>).quillbinder", a name that is free
QString placeBeside(const QString &folder);
// What a copy leaves out, by its path in the project's folder: what belongs to Live Sync, and who has the project open
bool leftOut(const QString &rel);
// The bytes of a folder (and the bytes that a copy needs free)
qint64 sizeOf(const QString &folder);
// Deletes the copy, and only that: a folder that is no project, or that does not have the name or the place of an old version, is left alone
bool remove(const QString &copy, QString *error);

} // namespace oldversion
} // namespace qb
