kind: fixed
areas: file-format
files: src/compile/DocxWriter.cpp
suites: qb_tests
state: finished

Every compiled Word file made Word say that it had found unreadable content, because the definition of the numbered lists had values Word cannot read; numbered lists also showed 720 in place of 1. A web link or a picture in a footnote, and a comment whose words have a footnote in the middle, were written in a way Word does not read either.
