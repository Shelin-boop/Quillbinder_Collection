kind: fixed
areas: behavior
files: src/ui/RecoverySheet.cpp, src/core/crypto/ProjectKeys.cpp
suites: v0115k, v0113u, v0113d
state: finished

A recovery sheet that was saved as a PDF no longer joins letters such as ff and fi into one sign, so its words can be copied and used as a password in GnuPG and Kleopatra. Quillbinder accepts the words of older sheets with such signs as well.
