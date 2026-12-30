kind: fixed
areas: ui, behavior
files: src/core/ReadAloud.cpp, src/core/ReadAloud.h, src/ui/ReadAloudPage.cpp, src/ui/ReadAloudPage.h, src/ui/ReadAloudController.cpp, src/ui/ReadAloudController.h, src/ui/AiDownloads.cpp, src/ui/AiDownloads.h, src/ui/Language.cpp
suites: v0114r, v0990n, v0990h, v0100s, v0100o
state: finished

Read Aloud fetches the voices of the language in use whenever they are missing, starts with the program's language, and says on its page what is missing and why no speed is measured. The button Measure starts the speed test, a reading measures the speed by itself from its second sentence on, and a test that a reading ended is taken up again.
