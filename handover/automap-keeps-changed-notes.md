kind: defect
areas: behavior
files: src/core/MindMap.cpp, src/ui/MindMapDoc.cpp
suites: v0108b
state: finished

When a document leaves a mind map's folder, the auto-map removes its note only when the writer did not change it; a note with the writer's own text, arrows, story logic or ticks stays as an ordinary note.
