kind: changed
areas: ui, behavior, file-format
files: src/core/ProjectPaper.*, src/core/PageSetup.*, src/core/PrintSettings.*, src/core/ProjectTypes.h, src/core/Project.cpp, src/core/SettingsFile.cpp, src/compile/CompileFormat.*, src/compile/Compiler.cpp, src/ui/PageDialogs.*, src/ui/PrintDialogs.*, src/ui/CompileDialog.*, src/ui/StartDialog.*, src/ui/FormatEditor.cpp, src/ui/OptionsDialog.cpp, src/ui/MainWindow.cpp, src/ui/MainWindowBars.cpp, src/ui/ManualWindow.cpp, translations/quillbinder_de.*
suites: v0112p, m6, m14
state: finished

A new project asks for its paper, and the pages on the screen, printing and compiled files use it; File > Paper Size and Margins (before: View > Text Editing > Page Size and Margins) changes it for all three or for some of them. The project file has a new attribute "paper" in its Compile settings and a new key "ownPaper" in its print settings; an earlier version ignores both and compiles on the paper of the compile format. Existing projects print and compile as before until the writer changes it. On a tablet, the system test's case A-W10 uses the four windows with a finger and a pen, wide and upright.
