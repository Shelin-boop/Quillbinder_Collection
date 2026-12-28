kind: changed
areas: ui, behavior, file-format
files: src/core/ProjectPapers.*, src/core/PageSetup.*, src/core/PrintSettings.*, src/core/ProjectTypes.h, src/core/Project.cpp, src/core/SettingsFile.cpp, src/compile/CompileFormat.*, src/compile/Compiler.cpp, src/ui/PageDialogs.*, src/ui/PrintDialogs.*, src/ui/CompileDialog.*, src/ui/StartDialog.*, src/ui/FormatEditor.cpp, src/ui/OptionsDialog.*, src/ui/OptionsDialogStorage.cpp, src/ui/AppSettings.*, src/ui/Profiles.cpp, src/ui/MainWindow.cpp, src/ui/MainWindowBars.cpp, src/ui/ManualWindow.cpp, translations/quillbinder_de.*
suites: v0112p, m6, m14, v0111f, v0901
state: finished

The pages on the screen, compiled files and the printer keep a paper each, set in their own places (the options of the main editor, the compile window, the print settings), and File > Paper Size and Margins shows all three with "Same paper for all three"; a new project asks for the paper and sets all three. The project file has new attributes in its Compile settings (paper, sheet, sheetWidth, sheetHeight, sheetLandscape), which an earlier version ignores: it compiles on the paper of the compile format; the program's settings have a new key, newPapers. Existing projects look, print and compile as before until the writer changes something (on a tablet: the system test's case A-W10).
