kind: changed
areas: behavior
files: src/core/Zip.cpp, src/core/Zip.h
suites: v0112b, v0650, v0903, v0111b
state: finished

A backup is made faster, above all on a computer with a virus scanner: several files are read and packed at the same time, and each is opened once. Every check of the finished backup is as before.
