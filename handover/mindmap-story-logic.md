kind: added
areas: ui, behavior, file-format
files: src/core/MindMap.cpp, src/core/MindMap.h, src/ui/MindMapController.cpp, src/ui/MindMapController.h, src/ui/MindMapScene.cpp, src/ui/MindMapScene.h, src/ui/MindMapView.cpp
suites: v0108a
state: finished

A mind-map note can be an event with the function AND, OR, XOR or NOT over the notes whose arrows point at it, and the writer ticks those inputs on the board. A reached event turns green and can be the input of another one; the map file stores the functions and the ticks.
