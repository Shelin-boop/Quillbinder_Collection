kind: changed
areas: other
files: official-addons/, tools/addon-entry.py, tools/download-page.py, addons/transcription-model/make-addon.sh, addons/translation-proofreading/source/packaging/make-package.py
suites: v060, v0913, v0100g
state: finished

The entries of the official add-ons describe the Android build alone, and their tool refuses an entry with a Linux or Windows part; the release text of an official add-on names no other system, and the add-ons page lists them as for Android. The packing script of Transcription Model names the app's runtime, without which the package tool refused it, and finds its library in either place it looks.
