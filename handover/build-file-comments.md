kind: defect
areas: other
files: CMakeLists.txt
suites: none
state: finished

Two comments of the build file had lost their first words when the Linux parts were taken out, so CMake stopped at once with a parse error and the fast build of 2c70109 made no APK. Both are comments again; every build file of the source parses.
