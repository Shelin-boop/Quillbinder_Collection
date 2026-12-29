kind: fixed
areas: ui, behavior
files: src/ui/TextEditor.cpp, src/ui/TextEditor.h, src/ui/TextColumnView.cpp
suites: v0106b, A-W07
state: finished

In a shared project, whoever went on writing in a document in which another device had just written, typed at the end of the document and not where the cursor was: the text is read from its file again then (emptied and filled), and the cursor, the selection, and the view did not go back to their place. They stay at the same words now, also when something was put in or taken out before them, and in both halves of a split editor. An old fault (since Live Sync is there); no text was lost by it.
