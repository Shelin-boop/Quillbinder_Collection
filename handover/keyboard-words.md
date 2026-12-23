kind: defect
areas: ui, behavior
files: src/android/MobileWords.cpp, src/android/Mobile.h, src/android/MobileCare.cpp, src/ui/TextEditor.cpp, src/ui/TextEditor.h, CMakeLists.txt
suites: v0109c, v1000a, m9, v0109b
state: finished

A word that the on-screen keyboard marks or writes stays in the text; before, Qt took it out until the keyboard let it go: a save was without it, and it came back without its bold, its comment or its footnote. What such a keyboard writes now comes in as keys, so the corrections while typing, the revision colors and the reserving of a shared document work with it. A list that opens meanwhile (quick search, script) leaves the keyboard open and stands above it.
