# Quillbinder's tool interface

`ToolApi.h` is Quillbinder's interface for writing tools (version 1.6), copied unchanged from Quillbinder's source (this repository's
`src/tools/ToolApi.h`). `QbAi.h` is the interface of its AI engine (version 4, for Hy-MT3 7B; `src/tools/QbAi.h`), copied
unchanged as well. The suite `translator` of the program compares both copies with the program's own files: copy them again after a change. Licence: as Quillbinder
(LICENSE in the repository's root): Apache License 2.0 for the copies taken from 0.80.0 to 0.99.x, GPL-3.0-or-later
for a copy taken from 0.100.0 on.

The add-on needs nothing else of Quillbinder: everything goes through these headers and Qt. The 1.0 and 1.1 parts
never change (the program reads tools built long ago), so the copy stays valid for later Quillbinder versions.
