kind: changed
areas: ui
files: src/ui/LiveSyncTab.cpp
suites: v0930d, ls7
state: finished

The Live Sync tab of the inspector scrolls when the pane is low. With its two new rows it was the tallest of the tabs and kept the inspector 58 pixels higher than before, whichever tab was open; in the upright layout the editor lost them.
