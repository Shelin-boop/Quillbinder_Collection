kind: fixed
areas: behavior
files: src/compile/PdfExporter.cpp
suites: v0112r, m14, v062
state: finished

A compiled PDF left empty space below a picture when the line spacing was more than one line, because the space was taken of the picture's height, too. The picture's line gets the same space as a line of text now, as in the Word file.
