# Quillbinder's tool interface

`ToolApi.h` is Quillbinder's interface for writing tools (version 1.3 since Quillbinder 0.99.0, 2026-11-27;
1.2 since 0.94.0 and 1.1 before), copied unchanged from Quillbinder's source (this repository's `src/tools/ToolApi.h`; the 1.1 copy was
taken at commit 7b5166520f0d94f749acb7089c10a4e37161e620, 0.91.1 beta, 2026-11-14). Licence: as Quillbinder
(LICENSE in the repository's root): Apache License 2.0 for the copies taken from 0.80.0 to 0.99.x, GPL-3.0-or-later
for a copy taken from 0.100.0 on.

The add-on needs nothing else of Quillbinder: everything goes through this header and Qt. The 1.0 and 1.1 parts
never change (the program reads tools built long ago), so the copy stays valid for later Quillbinder versions.
