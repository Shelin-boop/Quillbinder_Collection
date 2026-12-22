kind: fixed
areas: ui, behavior
files: src/ui/SpellChecker.cpp, src/ui/SpellChecker.h, src/ui/OptionsDialog.cpp, translations/quillbinder_de.ts, translations/quillbinder_de.qm
suites: v1000b, v0102a, v021
state: finished

Words added with Add to Dictionary in one project window stay in the list when another window adds one, and every window knows them as soon as the writer goes to it; before, the windows overwrote each other's words. A name now counts with a straight and a curly apostrophe alike, with an umlaut stored in either way, and in capitals at once. A word that could not be saved is tried again until the program is closed.
