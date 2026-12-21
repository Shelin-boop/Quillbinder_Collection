kind: changed
areas: other
files: src/ui/MainWindow.cpp
suites: 
state: finished

While a window opening a shared project waits for the Live Sync service (its old project already closed), it carries the property "qbLinking"; the system test's driver answers no question in that moment (on the tablet a question about the binder then ended the program, S-F14). Nothing changes for the writer.
