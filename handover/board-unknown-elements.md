kind: changed
areas: file-format
files: src/core/MindMap.cpp, src/core/Project.cpp, src/ui/MindMapDoc.cpp
suites: v0108a
state: finished

A mind map keeps the parts of its file that this version does not know and writes them back unchanged. A project whose mind maps use linked notes, the binder's auto-map or story logic now says that it needs version 0.108.0, so that an older version warns before it opens the project instead of silently losing them when it saves.
