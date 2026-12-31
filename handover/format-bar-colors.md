kind: changed
areas: ui, behavior
files: src/ui/ColorPickButton.*, src/ui/MainWindow*.cpp, src/ui/TextEditor.*, src/ui/MindMapController.cpp, src/ui/NoteFormatTarget.h, src/android/MobileCare.cpp
suites: v0115b, v0109c, v017, v0403, v0211, mmfmt
state: finished

The two color buttons of the format bar show the color of the text at the cursor or of the selection, and no longer the color that the next click would apply. A click on a button opens the colors, with the one used last in front, so that a finger reaches them, too. A tap elsewhere, a second tap, Android's Back, and writing on, also with the on-screen keyboard, close them; on a tablet the colors are large enough for a finger, and they stay open when a pen lifts beside the button.
