kind: fixed
areas: ui, behavior
files: src/android/MobileTouch.cpp, packaging/android/package/src/org/qtproject/qt/android/DragRepair.java, packaging/android/package/src/io/github/shelin_boop/quillbinder/PenActivity.java
suites: v0116a
state: finished

Dragging did nothing on a tablet except in the binder and the outliner: the cards of the corkboard, lines of a list that get another place, scenes for the timeline, words of a text. Three faults of Qt 6.12.1 for Android are put right in a class that takes the place of Qt's, and while a drag is on, the widgets no longer hear of the finger that Android took over (a word dragged within a text would have been there twice). What another app takes stays in the project: Qt reported it as moved, and it would have been taken out here.
