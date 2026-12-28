kind: fixed
areas: behavior
files: src/core/collab/Service.cpp
suites: v0112t, v0112n, ls5
state: finished

The part of Quillbinder Server for encrypted projects finds a device again whose address changed while the locks were closed. Before, it could go on calling at the old address and did not get the lead of the project back; no text was lost.
