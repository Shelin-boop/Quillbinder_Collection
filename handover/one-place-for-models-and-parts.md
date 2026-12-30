kind: changed
areas: ui, behavior, interface
files: src/core/Addons.*, src/core/AiCatalog.*, src/core/AiEngine.cpp, src/core/VoiceEngine.cpp, src/main.cpp, src/android/MobileStart.cpp, packaging/android/android-ci.sh, src/ui/AddonDialogs.*, src/ui/AiDownloadRow.*, src/ui/AiDownloads.*, src/ui/AiEngineBar.*, src/ui/AiInstallPanel.*, src/ui/AiModelForm.*, src/ui/AiModelList.*, src/ui/ToolAiModels.*, src/ui/ToolHost.*, src/ui/OptionsDialog.*, src/ui/PronunciationDialog.*, src/ui/handwriting/, src/tools/ToolApi.h, plugins/tools/speech-transcription/, plugins/tools/transcription-model/, addons/translation-proofreading/
suites: v0114o, v0111i, v0100f, v0100g, v0100h, v0100j, v0100l, v0990h, translator
state: finished

The AI models, voices and dictionaries of every function are in one list under File > Options > General > AI Models, and the page of each function has one line with one Download button. The three engines are parts of the program and are put back from the program's own files when one is missing or damaged. The tool interface is 1.9 (ToolModelFiles: files of a model from a folder, what a model is), and on a tablet Transcription Model is in the app now, so a model file of one's own can be used there.
