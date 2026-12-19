kind: defect
areas: protocol
files: src/core/collab/ClientSession.cpp
suites: ls4
state: finished

A Live Sync session whose connection breaks while it asks for the files of a change no longer tries to ask for the next file through the missing connection; it waits and takes the whole change once it is connected again. This was the only untested change of 0.108.0 and now has its check.
