kind: changed
areas: file-format, behavior
files: src/core/crypto/OpenPgp.cpp, src/core/crypto/OpenPgp.h
suites: v0114b, v0990e, v0990f
state: finished

The files of an encrypted project are packed before they are encrypted, when that makes them smaller. An encrypted project and its backups take about as much room as without encryption. Every version since 0.99.0 reads both kinds; a file from before is packed at its next save.
