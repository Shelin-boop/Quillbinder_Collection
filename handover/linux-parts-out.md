kind: removed
areas: other
files: src/, plugins/, engines/, addons/, tests/, CMakeLists.txt, tests/CMakeLists.txt, packaging/, tools/
suites: v060, v0700, v0810, v0902, v0913, v0940b, v0940d, v0990h, v0100c, v0100h, v0100k, v0100o, ls3
state: finished

The Android line holds nothing of Linux any more: the Linux code branches (the source as the Android build compiles it), the build for a PC, the AppImage and its scripts, the Linux workflows, tools and system-test runners, and the checks of those files. The suites read the Android release workflows where they read Linux's before.
