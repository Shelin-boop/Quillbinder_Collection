kind: defect
areas: behavior
files: src/import/FileImporter.cpp
suites: v0109b, v0940a
state: finished

Import and Split makes no empty last document when the file ends with a separator followed only by empty lines (the fix of Windows 0.109.0).
