kind: defect
areas: behavior
files: plugins/importers/word97/WordReader.cpp
suites: fuzz
state: finished

A damaged Word 97 file whose footnotes, endnotes or comments name text positions far outside the document no longer keeps the import busy for minutes: each note's text is limited to its own part of the document.
