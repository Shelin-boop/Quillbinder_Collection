kind: added
areas: ui, behavior, interface
files: addons/translation-proofreading/, addons/ai-engine/, engines/qbai/, src/tools/QbAi.h, src/tools/ToolApi.h, src/ui/ToolHost.cpp, tools/get-ai-engine.sh
suites: translator, v0100k, v0100c, v0990h
state: unfinished

The Translation Helper's standard model is Hy-MT3 7B by Tencent, which only translates and keeps the meaning of a sentence far more often than the two Qwen3 models (these proofread, go on working until Hy-MT3 is downloaded, and Qwen3 1.7B stays the standard on a computer with less than about 10 GB of memory); its new box Context lets the sentences around a text, in the helper and in the editor, go along with it. The AI Engine is version 1.4 for it: llama.cpp's libllama is back, and its interface has version 4 with a function that lets a language model answer a text. Unfinished: the pack aiengine of the new recipe has to be made by deps.yml and pinned, and the model runs on the processor only.
