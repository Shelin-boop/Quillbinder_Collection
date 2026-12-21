kind: defect
areas: behavior
files: src/ui/TextEditor.cpp
suites: v0106b
state: finished

In a shared document, a key typed in the moment the lock arrives, before its answer reached the editor, now goes in after the keys that waited for the lock; before, it went in ahead of them, and a fast writer could find two letters swapped at a pen handover ("aLptop" for "Laptop").
