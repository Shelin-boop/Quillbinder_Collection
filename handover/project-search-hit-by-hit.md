kind: changed
areas: ui, behavior
files: src/ui/BinderPanel.cpp, src/ui/BinderPanel.h, src/ui/MainWindowSearch.cpp, src/ui/EditorPane.cpp, src/ui/EditorPane.h, src/ui/TextEditor.cpp, src/ui/TextEditor.h
suites: v0108a, m8
state: finished

The project search has Previous Hit and Next Hit (F3 and Shift+F3 while the find bar is closed), and each opens its result at the hit, marked stronger than the other matches in the editor. A search that runs again, after an edit or by the search field's own timer, keeps the hit the writer is at.
