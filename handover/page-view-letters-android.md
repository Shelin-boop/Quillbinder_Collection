kind: fixed
areas: ui, behavior
files: src/core/DocumentStore.cpp, src/core/DocumentStore.h, src/core/PageSetup.cpp, src/core/PageSetup.h
suites: m6, m14, v0112p
state: finished

Page View on a tablet shows the same pages as on a PC. The letters were a quarter too small for the sheet, because Android counts 72 pixels to an inch, so a page held more text and the page numbers were others. The text looks larger there now; without Page View nothing changes, and no text is changed.
