kind: defect
areas: behavior
files: src/ui/TextEditor.cpp
suites: 
state: finished

On the tablet, a mouse drag in the text selects it: what the input method is composing at the cursor is committed before a press, so that Qt no longer hands the press to the input method. The system test's A-I01 checks it.
