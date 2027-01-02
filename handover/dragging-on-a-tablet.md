kind: fixed
areas: ui, behavior
files: packaging/android/package/src/org/qtproject/qt/android/DragRepair.java, packaging/android/package/src/io/github/shelin_boop/quillbinder/PenActivity.java
suites: v0116a
state: finished

Dragging did nothing on a tablet except in the binder and the outliner: the cards of the corkboard, lines of a list that get another place, scenes for the timeline, words of a text. Three faults of Qt 6.12.1 for Android, each put right in a class that takes the place of Qt's. What another app takes stays in the project: Qt reported it as moved, and it would have been taken out here.
