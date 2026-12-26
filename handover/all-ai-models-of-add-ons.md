kind: fixed
areas: ui, interface
files: src/tools/ToolApi.h, src/ui/ToolAiModels.h, src/ui/ToolAiModels.cpp, src/ui/AiModelWindow.h, src/ui/AiModelWindow.cpp, src/ui/OptionsDialog.cpp, src/ui/ToolHost.h, src/ui/ToolHost.cpp, addons/translation-proofreading/source/src/TranslateTool.h, addons/translation-proofreading/source/src/TranslateTool.cpp, addons/translation-proofreading/source/src/OptionsPage.h, addons/translation-proofreading/source/src/OptionsPage.cpp, addons/translation-proofreading/source/src/ModelStore.cpp
suites: v0111i, v0100c, v0100f, v0100j, v0100k, v0100o, v061, v0920, v0990b, v1100t, translator
state: finished

The window with all AI models and the line that counts them now also show the four models of the Translation Helper, with their size, the memory they need, whether they fit the computer and whether they are downloaded, and the models can be downloaded and removed there. The Translation Helper 2.2 names its models through a new optional part of the interface for tools, version 1.8. An older helper goes on working, and the window says that it has to be updated.
