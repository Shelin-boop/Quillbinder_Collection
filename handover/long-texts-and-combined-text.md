kind: changed
areas: ui, behavior
files: src/ui/SpellChecker.cpp, src/ui/SpellChecker.h, src/ui/TextEditor.cpp, src/ui/TextEditor.h, src/ui/TextColumnView.cpp, src/text/PageLayout.cpp, src/text/PageLayout.h
suites: v1100a, v1000b, v021, v0950b, v0930f
state: finished

A very long text with thousands of paragraphs opens, zooms and takes a word into the dictionary about seven to twenty times faster, because its display (spelling marks, zoomed sizes, link colors) is put on in one go and the text laid out once, not once for each paragraph. A Combined Text of hundreds of documents appears about four times faster, because the documents take their places together. What is stored, marked, undone and sent by Live Sync is unchanged.
