kind: changed
areas: behavior, other
files: src/ui/AiDownloads.cpp, THIRD-PARTY.md, docs/manual.md, packaging/android/android-ci.sh, .github/workflows/android.yml, .github/workflows/release-android.yml, tools/update-feed.py, tools/download-page.py
suites: v0990h, v050
state: finished

The APK is the full version: it carries the AI Engine, the Handwriting Engine and the Small Voices Engine and installs them at its first start, and Install the Engine installs the app's own engine again without a download. The release publishes the APK that the fast build made in its release form and started on an emulated tablet, signed, with no engine packages and no second build; the update file's Android block names no engine package.
