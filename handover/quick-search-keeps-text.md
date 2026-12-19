kind: changed
areas: ui, behavior
files: src/ui/MainWindowBars.cpp, src/ui/MainWindowSearch.cpp, src/ui/QuickSearchKeys.*, src/ui/TargetLineEdit.h
suites: v0109a, m8, fixes, v0106b
state: finished

A click on a finding of the quick search opens the document at the found word, marked and selected, and folds the list up; the field keeps the searched text instead of being emptied. A click into the field drops the findings down again, made anew from the project; the list holds all findings and follows the text, and the X empties the field and the list.
