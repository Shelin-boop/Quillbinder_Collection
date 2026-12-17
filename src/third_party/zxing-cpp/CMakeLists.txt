# 1.0 (card N4): ZXing-C++ 3.1.1 (Apache-2.0; its libzueci part BSD-3-Clause), built from this copy of its source and linked
# statically, for the QR code of Live Sync's invitations (written on all three systems, read on Android). Only what that needs:
# the QR code, the readers and the old writer (ZXING_WRITERS=OLD: zint, which the new writer needs, is not here), no C API.
# ZXing's own files need C++20; this directory sets it for them only (the program stays C++17).
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(BUILD_SHARED_LIBS OFF)
set(CMAKE_AUTOMOC OFF) # (no Qt in ZXing's own files; its Qt example header is not built)
set(CMAKE_AUTOUIC OFF)
set(CMAKE_AUTORCC OFF)
set(ZXING_READERS ON)
set(ZXING_WRITERS OLD)
set(ZXING_C_API OFF)
set(ZXING_USE_BUNDLED_ZINT OFF)
set(ZXING_DISABLE_PCH ON)
foreach(format 1D AZTEC DATAMATRIX MAXICODE PDF417)
  set(ZXING_ENABLE_${format} OFF)
endforeach()
set(ZXING_ENABLE_QRCODE ON)
add_subdirectory(core EXCLUDE_FROM_ALL)
