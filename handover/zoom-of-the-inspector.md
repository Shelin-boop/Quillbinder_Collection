kind: changed
areas: ui
files: src/ui/Zoom.cpp, src/ui/ObjectsUi.cpp, addons/translation-proofreading/source/src/Panel.cpp, addons/translation-proofreading/source/src/Panel.h
suites: v1100z, translator, v0100k, v021, v0211, v0950a
state: finished

Every text, button and drop-down list of the inspector follows its zoom; before, the strip of the translation server and the colored buttons of Objects kept their size, and every drop-down list kept its height. The Translation Helper is zoomed as a whole, and where the system gives its font in pixels (Android) its fields have the size of the text around them.
