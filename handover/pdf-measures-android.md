kind: fixed
areas: behavior
files: src/compile/PdfExporter.cpp, src/core/PageSetup.cpp, src/core/PageSetup.h
suites: v0112r, v0112h, m14
state: finished

In PDFs and prints made on a tablet, pictures, fixed line heights, tab stops, and the lines and spaces of tables were a third too large, because Android counts 72 pixels to an inch and the program took 96 for granted. The program asks Qt now. Word files and E-books were not affected.
