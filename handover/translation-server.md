kind: added
areas: ui, behavior, interface, protocol
files: translation-server/, src/core/translation/, src/core/collab/net/Discovery.cpp, src/core/collab/net/Mdns.cpp, src/tools/ToolApi.h, src/ui/ToolHost.cpp, src/ui/TranslationServerDialog.cpp, src/ui/SecretPlace.cpp, addons/translation-proofreading/source/src/, tools/update-feed.py, tools/release-notes.py, tools/download-page.py, .github/workflows/release.yml
suites: v1100t, translator, ls2, v061, v0990b, v0103a, v0902, v0904, v0920, v0940b, v0940d, v0100h
state: finished

The Translation Helper can translate on a strong computer of the writer's own: the new program Quillbinder Translation Server runs Hy-MT3 there on the graphics card, always over an encrypted connection and only for devices that were paired with it by six digits. The tool interface is version 1.7 for it, with three new functions at its end (the paired server, the window that pairs it, and its table of the AI engine's kind). The server listens on TCP port 50574 and is found through mDNS: by its paired devices always, by others only while its pairing window is open.
