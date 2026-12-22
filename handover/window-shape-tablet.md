kind: defect
areas: ui, behavior
files: src/ui/MainWindow.h, src/ui/MainWindowPanes.cpp, src/android/MobileBars.cpp, src/android/MobileCare.cpp
suites: v0930d
state: finished

The layout of the panes goes by the window without the on-screen keyboard, whose height was read in the wrong unit, so a wide window no longer turns upright by itself; and the main window always has the size of the screen, so that its menu bar and toolbars are not cut off after the tablet was turned.
