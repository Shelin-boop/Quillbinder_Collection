kind: fixed
areas: tablet, runtime
files: src/android/MobileStart.cpp
suites: v0114o
state: finished

A tablet copied the engines of the AI functions out of the APK at every start and threw the copies away, because the start asked for a mark whose name nothing had written since Android 0.100.0. Now it asks for the mark of the installed APK, so the copies are made once after an installation or an update.
