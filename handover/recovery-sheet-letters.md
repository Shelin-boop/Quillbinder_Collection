kind: fixed
areas: behavior
files: src/ui/RecoverySheet.cpp, src/core/crypto/ProjectKeys.cpp
suites: v0115k, v0113u, v0113d
state: finished

The words of a recovery sheet are accepted as they are copied out of a PDF, where a font can join letters such as ff and fi into one sign. The tablet itself prints no sheet; the PDF of a computer has every letter by itself since 0.115.0.
