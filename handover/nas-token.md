kind: added
areas: ui, behavior, file-format, protocol
files: nas-server/src/Token.*, nas-server/src/LockBox.*, nas-server/src/Locks.*, nas-server/src/LocksPage.cpp, nas-server/token/quillbinder-token/quillbinder-token.ino
suites: v0112t, v0112n
state: finished

A token can be a lock of the encrypted projects on Quillbinder Server: a small ESP32-C3 board in the home network, which the server asks once a minute. Its program is one sketch for the Arduino IDE, it is paired by its button on the server's page, and spare tokens are possible.
