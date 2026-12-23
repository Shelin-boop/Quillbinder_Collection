kind: defect
areas: ui, behavior
files: src/ui/TextEditor.cpp, src/ui/ObjectsUi.cpp, src/ui/ObjectsUi.h, src/ui/MindMapScene.cpp, src/text/TextUtil.cpp, src/text/TextUtil.h, src/android/MobileWords.cpp
suites: v1000a
state: finished

Enter on an empty line adds a line and keeps the format; before, it was ignored there and took the spacing, indent and font from the text typed after it. Enter over a selection that ends on an empty line replaces the selection; before, the text stayed and lost its formatting, its comments and its footnotes. The long text fields of objects and the notes of mind maps got the same fix, Enter no longer changes a read-only text, and Enter on the on-screen keyboard does what the Enter key does.
