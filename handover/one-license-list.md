kind: removed
areas: other
files: resources/resources.qrc, tools/gen-resources.py, packaging/android/android-resources.py, tools/security-watch.json, tools/security-watch.py, THIRD-PARTY.md
suites: secwatch
state: finished

The source keeps only the license list of what the APK ships; the AppImage's list is gone. The security watch no longer asks about the AppImage's Ubuntu packages or the zlib inside Qt's Linux build, which the app does not carry, and the watch now runs with a list that names no Ubuntu packages.
