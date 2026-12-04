// Windows 0.100.0: the file names of the engine libraries the suites load, per system (string literals, so that
// QStringLiteral("<folder>/" QB_TEST_QBAI) works). On Linux they are the names the suites used before.
#pragma once
#if defined(_WIN32)
#define QB_TEST_QBAI "qbai.dll"
#define QB_TEST_QBKOKORO "qbkokoro.dll"
#define QB_TEST_ORT "onnxruntime.dll"
#else
#define QB_TEST_QBAI "libqbai.so.1"
#define QB_TEST_QBKOKORO "libqbkokoro.so.1"
#define QB_TEST_ORT "libonnxruntime.so.1"
#endif
