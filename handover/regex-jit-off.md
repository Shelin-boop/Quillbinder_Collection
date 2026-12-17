kind: changed
areas: behavior
files: src/main.cpp
suites: v019
state: finished

Regular expressions run without the just-in-time compiler of PCRE2 10.49 inside Qt 6.12.1, which has two out-of-bounds writes. The program's self-test fails when that compiler is on.
