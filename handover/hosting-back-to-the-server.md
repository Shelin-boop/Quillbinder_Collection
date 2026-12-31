kind: fixed
areas: behavior
files: src/core/collab/ClientSession.cpp, src/core/collab/ClientSession.h, src/core/collab/Service.cpp
suites: v0114f, v0115h
state: finished

A Quillbinder server gets the hosting of a project back also when a file in the folder of the hosting device was changed from outside before its first start with 0.114. The server compares its copy with the host's after a hand-over that was refused, a text that differs becomes a question with both versions, and the next hand-over goes through. Before, the PC hosted the project for good, and the server only followed.
