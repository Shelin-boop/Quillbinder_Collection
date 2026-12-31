kind: changed
areas: ui, file-format
files: src/core/crypto/ProjectKeys.h, src/core/crypto/ProjectKeys.cpp, src/core/Project.cpp, src/core/Backup.cpp, src/core/DecryptCopy.cpp, src/ui/RecoverySheet.cpp
suites: v0113d, v0113k, v0113u, v0114c
state: finished

The recovery sheet, the README of every encrypted backup, the guide under Help, and the manual say that the six words, with one space between them, are the password that Kleopatra or GnuPG asks for. The name of a new recovery key says it as well, because that name is the only text of ours in the window of those programs; the files stay readable for 0.113. A tablet does not print the sheet, so its window with the words says it.
