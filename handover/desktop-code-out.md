kind: removed
areas: ui
files: src/ui/AppMenuEntry.cpp, src/ui/AppMenuEntry.h, src/core/Uninstall.cpp, src/core/Uninstall.h, src/ui/UninstallDialog.cpp, src/ui/UninstallDialog.h, src/ui/MainWindow.cpp, src/ui/MainWindow.h, src/ui/MainWindowBars.cpp, src/ui/FirstStartDialog.cpp, src/ui/FirstStartDialog.h, src/main.cpp, src/android/MobileStart.cpp
suites: v0940b, v0104a, v0106w, v0108b, v0990g, m10, ls3
state: finished

The app no longer carries the desktop's application menu entry (Help's hidden Add to Application Menu, the first start's question about it) or Help > Uninstall with its window, which a tablet never showed: Android lists the app and removes it with its folders. The suites check that the tablet has neither; the Linux line's checks of both went with the code.
