kind: added
areas: ui, behavior, interface
files: addons/translation-proofreading/, src/tools/ToolApi.h, src/ui/ToolHost.cpp, src/ui/ToolHost.h, src/ui/SecretPlace.cpp
suites: deepl, v0103a, translator, v061, v0990b
state: unfinished

As on Linux 0.110.0, the Translation Helper can translate with the internet service DeepL instead of a model on the tablet: off at the start, with a key of the writer's own from a paid DeepL plan (a free key is refused with the reason; the key lies in the Android Keystore or behind the Quillbinder PIN), sent only when the writer presses its button, marked as online in the helper all the time. Unfinished: it was tried with a stand-in only, not with the real DeepL.
