kind: added
areas: ui, behavior, file-format
files: src/core/Series.cpp, src/core/Series.h, src/core/SeriesPlaces.cpp, src/core/SeriesPlaces.h, src/core/Objects.cpp, src/core/Objects.h, src/core/Project.cpp, src/core/ProjectCheck.cpp, src/core/ProjectTemplates.cpp, src/core/collab/Reconcile.cpp, src/core/collab/TakeIn.cpp, src/ui/SeriesUi.cpp, src/ui/SeriesUi.h, src/ui/ObjectsUi.cpp, src/ui/ObjectsUi.h, src/ui/MainWindow.cpp, src/ui/MainWindow.h, src/ui/MainWindowBars.cpp, src/ui/MainWindowExtras.cpp, src/ui/ManualWindow.cpp
suites: v0116s, v0111r, v020, v0115b, m13
state: finished

The books of a series share their characters, places, and things: a sheet changed in one book is taken over by the others, and each book adds what is different in it. Every book keeps complete sheets of its own in its project folder (new files in tooldata/series), writes only into itself, and keeps both texts when two books changed the same field.
