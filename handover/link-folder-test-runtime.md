kind: changed
areas: other
files: src/ui/ToolHost.cpp
suites: 
state: finished

On the tablet a program started with XDG_RUNTIME_DIR (only the system test does that) keeps its link between running programs there, as on Linux; the test's second "computer" (X-08) then opens the project itself instead of handing it to the first program.
