kind: changed
areas: other
files: tests/v0100f_tests.cpp, tests/v0100o_tests.cpp, tests/v0812_tests.cpp, tests/v0931_tests.cpp, tests/wan3_tests.cpp, tests/v0930f_tests.cpp
suites: v0100f, v0100o, v0812, v0931, wan3, v0930f
state: finished

Checks that waited a fixed time before looking at a window's state now wait for that state (at most 5 s), and v0930f compares the documents' files, not this computer's layout file; Linux's full run of 0.109.0 had no failure caused by timing.
