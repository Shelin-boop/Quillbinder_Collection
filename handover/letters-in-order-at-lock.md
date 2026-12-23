kind: fixed
areas: ui, behavior
files: src/ui/TextEditor.cpp
suites: v0106b
state: finished

In a document shared with Live Sync, a letter typed in the moment when the edit lock had just come but its answer had not yet reached the editor went in before the letters that waited for the lock ("aLptop" for " Laptop"). It now goes behind them, as on Android since 0.109.0.
