kind: added
areas: ui, behavior, interface
files: addons/translation-proofreading/, addons/ai-engine/, engines/qbai/, src/tools/QbAi.h, src/tools/ToolApi.h, src/ui/ToolHost.cpp, src/core/AiEngine.cpp, tools/get-ai-engine.sh, packaging/android/android-ai-engine.sh, packaging/android/android-engines.sh
suites: translator, v0100k, v0100c, v0990h
state: unfinished

As on Linux 0.110.0, the Translation Helper's standard model is Hy-MT3 7B, which only translates and keeps the meaning of a sentence far more often than the two Qwen3 models; on a tablet with 8 GB of memory it is the smaller file of the same model, Hy-MT3 7B small, and below about 7 GB Qwen3 1.7B, and the new box Context lets the sentences around a text go along with it. The AI Engine inside the app is version 1.4 for it, with llama.cpp's libllama, which the program loads before the engine as its other parts. Unfinished: how fast the small model is on a real tablet is not known yet.
