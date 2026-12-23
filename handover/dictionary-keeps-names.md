kind: changed
areas: ui, behavior
files: src/ui/SpellChecker.cpp, src/ui/SpellChecker.h, src/ui/OptionsDialog.cpp, translations/quillbinder_de.ts, translations/quillbinder_de.qm
suites: v1000b, v0102a, v021
state: finished

A name added with Add to Dictionary now counts with a straight and a curly apostrophe alike, with an umlaut stored in either way, and in capitals at once. A word that could not be saved is tried again until the app is closed, and a change of the word list from outside is kept.
