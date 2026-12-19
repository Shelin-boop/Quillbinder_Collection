kind: changed
areas: other
files: tools/security-watch.json, packaging/android/collect-licenses-android.py, tests/security_watch_tests.py
suites: secwatch
state: finished

The security watch names only what the APK carries, each part by its use on the tablet: whisper.cpp 1.9.5 with its ggml copy and espeak-ng left it (the app uses the AI engine's whisper.cpp 1.9.6 and its own voice engine), and Qt's Wayland part left its Qt modules. The license script keeps the APK's list with that list as its base, so it runs again without the Windows list it read before.
