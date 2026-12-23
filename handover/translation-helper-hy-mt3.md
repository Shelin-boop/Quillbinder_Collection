kind: added
areas: ui, behavior, interface
files: addons/translation-proofreading/, addons/ai-engine/, engines/qbai/, src/tools/QbAi.h, src/tools/ToolApi.h, src/ui/ToolHost.cpp, tools/get-ai-engine.sh, tools/models/, .github/workflows/models-8.yml
suites: translator, models8, v0100k, v0100c, v0990h
state: unfinished

The Translation Helper's standard model is Hy-MT3 7B by Tencent, which only translates and keeps the meaning of a sentence far more often than the two Qwen3 models (these proofread, go on working until Hy-MT3 is downloaded, with 8 GB of memory a smaller file of the same model is the standard, Hy-MT3 7B small, and below about 7 GB Qwen3 1.7B); its new box Context lets the sentences around a text, in the helper and in the editor, go along with it. The AI Engine is version 1.4 for it: llama.cpp's libllama is back, and its interface has version 4 with a function that lets a language model answer a text. Unfinished: the pack aiengine of the new recipe has to be made by deps.yml and pinned, the project's own copy of the small file has to be published (models-8.yml) and named in the add-on's catalog, and the model runs on the processor only.
