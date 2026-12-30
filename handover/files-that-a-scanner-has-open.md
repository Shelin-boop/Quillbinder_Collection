kind: fixed
areas: behavior
files: src/core/Backup.cpp, src/core/OldVersion.cpp
suites: v0113k, v0113c
state: finished

From the Windows line, no change for a tablet: the encrypted backup of a large project is closed before it gets its name, and the copy of the old version gets its name also when a virus scanner has one of its new files open for a moment.
