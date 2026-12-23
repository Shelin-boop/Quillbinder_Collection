kind: fixed
areas: ui, behavior
files: src/ui/WindowCare.cpp
suites: v0901
state: finished

A slow click on the first line in sight of a long list, or of the list of a choice such as a font list, chooses that line even when the mouse slips by a few pixels while the button is down. Before, Qt took the smallest move for a drag and scrolled the list by itself, so the click chose a line further up.
