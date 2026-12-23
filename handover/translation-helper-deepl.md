kind: added
areas: ui, behavior, interface
files: addons/translation-proofreading/, src/tools/ToolApi.h, src/ui/ToolHost.cpp, src/ui/ToolHost.h, src/ui/SecretPlace.cpp
suites: deepl, v0103a, translator, v0100q, v061, v0990b
state: unfinished

The Translation Helper can translate with the internet service DeepL instead of a model on this computer: off at the start, with a key of the writer's own (kept by the program through the new functions secret and setSecret of tool interface 1.7), sent only when the writer presses its button, marked as online in the helper all the time, with a warning about what DeepL may do with texts without a paid plan. Its messages about the work are in German in a German program now. Unfinished: it was tried with a stand-in only, not with the real DeepL, and the writer has to settle with DeepL whether a free key may be used.
