kind: fixed
areas: ui
files: src/ui/Windows.cpp
suites: v021
state: finished

In focus mode the bar at the bottom stays while its zoom list is open or one of its sliders is held. Before, the list reached up beyond the edge where the bar hides, so the bar and the list closed as soon as the mouse went up to an entry, and the zoom could not be chosen with the mouse.
