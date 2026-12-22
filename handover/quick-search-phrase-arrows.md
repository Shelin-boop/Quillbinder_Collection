kind: changed
areas: ui, behavior
files: src/core/Search.*, src/ui/MainWindow.*, src/ui/MainWindowBars.cpp, src/ui/MainWindowSearch.cpp, src/ui/QuickSearchKeys.*, src/ui/EditorPane.cpp
suites: v0109b, v0109a, v0106b, m8, fixes, qb_tests
state: finished

The quick search, as the writer chose it on 2026-12-21: the typed text is searched as one phrase (one entry per document, from two letters), Down and Up leave the typed text in the field, and two arrows inside the field go from match to match in the open document, then on to the next document of the list, around from the end to the start. The X also removes the marks and the arrows.
