kind: defect
areas: other
files: tools/download-page.py, .github/workflows/release-android.yml
suites: dlpage, v060
state: finished

The add-ons page that the Android release writes said "for Android" for every official add-on; it now names the systems that have a package on the add-on's published releases, and Android where the app carries it (Transcription Model: Linux and Windows; Translation Helper: Linux and Android). An add-on that no system has yet is left off the page. The page job no longer takes a Windows or Android release without a label (Windows 0.109.1 is tagged v0.109.1-windows) for Linux's.
