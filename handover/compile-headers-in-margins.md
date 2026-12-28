kind: fixed
areas: behavior
files: src/compile/DocxWriter.cpp, src/compile/PdfExporter.cpp, src/compile/Compiler.cpp, src/compile/Look.cpp
suites: v0112h, qb_tests
state: finished

Headers and footers of a compiled Word file stay in the margins and no longer move the text when the margins are small, and they have the size the format says. The table of contents of a Word file has a page of its own. Placeholders in the left and right footer are filled in.
