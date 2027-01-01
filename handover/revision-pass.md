kind: added
areas: ui, file-format
files: src/compile/PageBook.h, src/compile/PdfExporter.cpp, src/compile/Compiler.cpp, src/compile/Compiler.h, src/core/RevisionMarks.cpp, src/core/RevisionMarks.h, src/core/DocumentStore.cpp, src/core/DocumentStore.h, src/core/Project.cpp, src/core/Project.h, src/ui/RevisionPages.cpp, src/ui/RevisionPages.h, src/ui/RevisionWindow.cpp, src/ui/RevisionWindow.h, src/ui/RevisionList.cpp, src/ui/RevisionList.h, src/ui/MainWindowRevision.cpp, src/ui/MainWindow.cpp, src/ui/MainWindow.h, src/ui/MainWindowBars.cpp, src/ui/MainWindowLiveSync.cpp, src/ui/TextEditor.cpp, src/ui/TextEditor.h
suites: v0116r, v062, v0641, m14, v0112r, v0112h, m13, sticky
state: finished

Project > Revision Pass shows the book as finished pages on which the writer marks passages with pen, mouse, or finger; every mark becomes an item on a to-do list beside the pages and in the inspector (Project > Revision To-Do List), from which the editor shows the passage. A mark stays at its passage when the text changes, and never changes the text. The marks are files of the project (tooldata/revision/), which older versions carry along and leave alone.
