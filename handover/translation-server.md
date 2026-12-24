kind: added
areas: ui, behavior, interface, protocol
files: src/core/translation/, src/core/collab/net/Discovery.cpp, src/core/collab/net/Mdns.cpp, src/tools/ToolApi.h, src/ui/ToolHost.cpp, src/ui/TranslationServerDialog.cpp, src/ui/SecretPlace.cpp, addons/translation-proofreading/source/src/, tools/update-feed.py, tools/download-page.py
suites: v1100t, translator, ls2, v061, v0990b, v0103a
state: finished

The Translation Helper can translate on a strong computer of the writer's own, where the new program Quillbinder Translation Server of the Linux version runs Hy-MT3 on the graphics card: always over an encrypted connection and only for a tablet that was allowed there: the server asks once about a new device and lets it in by its key from then on, from every private network; the tablet keeps all addresses of the server and tries them. The tool interface is version 1.7 for it, with three new functions at its end (the paired server, the window that connects with it, and its table of the AI engine's kind). The tablet only connects outward (TCP port 50574) and finds the server through mDNS.
