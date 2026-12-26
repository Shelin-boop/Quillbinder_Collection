kind: fixed
areas: ui
files: src/ui/FontBox.cpp
suites: v0111f, v018
state: finished

The Font list does nothing any more when Qt empties its fonts at the very end of the program. It crashed there when a window was still open.
