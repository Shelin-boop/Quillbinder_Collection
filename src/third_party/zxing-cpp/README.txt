ZXing-C++ 3.1.1 (https://github.com/zxing-cpp/zxing-cpp, release v3.1.1, file zxing-cpp-3.1.1.tar.gz,
SHA-256 c3c02c29c0b519de7bd4e25b376e606e87f0761befd1282815642a2246613d14).

What is here: the release's LICENSE and its folder core/ (the library's build file and sources), unchanged, without
core/src/libzint (the zint library, used only by the new writer, which Quillbinder does not build). CMakeLists.txt in
this folder is Quillbinder's own: it chooses the QR code, the readers and the old writer, and C++20 for these files.

Licenses: Apache License 2.0 (LICENSE); the part core/src/libzueci is under the BSD-3-Clause license (Copyright (C) 2022
gitlost). Both texts are in packaging/linux/licenses/zxing-cpp.txt.
