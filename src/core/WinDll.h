// Windows 0.100.0: loading an engine library whose own DLLs lie beside it (the AI engine package: qbai.dll with ggml,
// whisper.cpp and qwentts.cpp in engine/lib). Windows looks for a DLL's dependencies in the program's folder and the
// system's, not in the folder of the DLL that needs them, and QLibrary loads by the plain search order. So the library is
// loaded once with its own folder searched first; the module stays loaded, and QLibrary finds it by its path.
// Windows only; nothing on the other systems.
#pragma once

#if defined(Q_OS_WIN) || defined(_WIN32)
#include <QDir>
#include <QFileInfo>
#include <QString>
#include <qt_windows.h>

namespace qb::win {

inline bool loadWithOwnFolder(const QString &path)
{
    const QString native = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
    return LoadLibraryExW(reinterpret_cast<LPCWSTR>(native.utf16()), nullptr,
                          LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS) != nullptr;
}

} // namespace qb::win
#endif
