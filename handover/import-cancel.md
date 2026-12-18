kind: changed
areas: ui, behavior
files: src/import/FileImporter.cpp, src/ui/MainWindow.cpp
suites: v0108b
state: finished

Import > Files and files dropped into the binder are read beside the window: a file that takes long shows a window that names it, with Cancel, and the program stays responsive. Cancel imports neither that file nor the ones after it.
