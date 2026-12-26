kind: fixed
areas: ui, file-format
files: src/ui/FontBox.*, src/ui/FormatDialogs.cpp, src/ui/FormatEditor.cpp, src/ui/MainWindowBars.cpp, src/ui/MindMapUi.*, src/ui/OptionsDialog*, src/ui/PrintDialogs.*, src/ui/ProjectSettingsDialog.*, src/ui/ScriptDialogs.*, src/text/RtfIO.cpp, src/text/Script.cpp, src/text/DisplayFormat.cpp
suites: v0111f
state: finished

A font that is not on the computer is shown by its own name with "(missing)" in every list of fonts, and the text keeps it; before, the lists showed another font and could give it to the text for good. Fonts and styles whose names hold letters like ä or é keep them when an RTF project is read.
