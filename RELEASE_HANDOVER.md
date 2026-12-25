# Quillbinder 0.110.0 beta (Linux)

| | |
|---|---|
| Version | 0.110.0 beta |
| Release | tested |
| Tag | v0.110.0-beta |
| Source commit | 8d645c1fdd240833233fed815db4995536e5c0c1, 2026-12-24 20:46 UTC |
| Previous release | v0.109.4-beta, fcea669b984f7b121b8bb58254984d660df80c37 |
| Commits | 6 |

## 1 Functionality

### Added
- **translation-helper-hy-mt3** (verified): The Translation Helper's standard model is Hy-MT3 7B by Tencent, which only translates and keeps the meaning of a sentence far more often than the two Qwen3 models (these proofread, go on working until Hy-MT3 is downloaded, with 8 GB of memory a smaller file of the same model is the standard, Hy-MT3 7B small, and below about 7 GB Qwen3 1.7B); its new box Context lets the sentences around a text, in the helper and in the editor, go along with it. The AI Engine is version 1.4 for it: llama.cpp's libllama is back, and its interface has version 4 with a function that lets a language model answer a text. The model runs on the processor only. Files: `addons/translation-proofreading/`, `addons/ai-engine/`, `engines/qbai/`, `src/tools/QbAi.h`, `src/tools/ToolApi.h`, `src/ui/ToolHost.cpp`, `tools/get-ai-engine.sh`, `tools/models/`, `.github/workflows/models-8.yml`. Suites: translator, models8, v0100k, v0100c, v0990h.
- **translation-server** (verified): The Translation Helper can translate on a strong computer of the writer's own: the new program Quillbinder Translation Server runs Hy-MT3 there on the graphics card, always over an encrypted connection and only for devices that were allowed there: the server asks once about a new device and lets it in by its key from then on, from every private network; the device keeps all addresses of the server and tries them. The tool interface is version 1.7 for it, with three new functions at its end (the paired server, the window that connects with it, and its table of the AI engine's kind). The server listens on TCP port 50574 and is found through mDNS while it is on. Files: `translation-server/`, `src/core/translation/`, `src/core/collab/net/Discovery.cpp`, `src/core/collab/net/Mdns.cpp`, `src/tools/ToolApi.h`, `src/ui/ToolHost.cpp`, `src/ui/TranslationServerDialog.cpp`, `src/ui/SecretPlace.cpp`, `addons/translation-proofreading/source/src/`, `tools/update-feed.py`, `tools/release-notes.py`, `tools/download-page.py`, `.github/workflows/release.yml`. Suites: v1100t, translator, ls2, v061, v0990b, v0103a, v0902, v0904, v0920, v0940b, v0940d, v0100h.

### Changed
- **corrected-test-runs-alone** (verified): A complete test run is asked for only when the software itself changed: a test case that was wrong is corrected and runs again alone. Nothing changes in the program. Files: `tools/release-gate.py`, `tools/ci-branch.sh`, `tests/test-only-files.txt`, `.github/workflows/linux.yml`, `.github/workflows/system-test.yml`, `.github/workflows/release.yml`. Suites: relgate.
- **long-texts-and-combined-text** (verified): A very long text with thousands of paragraphs opens, zooms and takes a word into the dictionary about seven to twenty times faster, because its display (spelling marks, zoomed sizes, link colors) is put on in one go and the text laid out once, not once for each paragraph. A Combined Text of hundreds of documents appears about four times faster, because the documents take their places together. What is stored, marked, undone and sent by Live Sync is unchanged. Files: `src/ui/SpellChecker.cpp`, `src/ui/SpellChecker.h`, `src/ui/TextEditor.cpp`, `src/ui/TextEditor.h`, `src/ui/TextColumnView.cpp`, `src/text/PageLayout.cpp`, `src/text/PageLayout.h`. Suites: v1100a, v1000b, v021, v0950b, v0930f.
- **version-0110-0** (verified): The version is 0.110.0 beta: a new function (the Translation Helper 2.1) raises the middle number, on all three systems. Files: `CMakeLists.txt`, `README.md`. Suites: verlines.

### Fixed
- **connection-without-a-network** (verified): When a device has no way at all to another one (its network is off), the failed attempt of Live Sync and of the translation server's connection is noticed at once; before, the attempt never came to an end by itself, and the next one waited for it. Files: `src/core/collab/net/TlsLink.cpp`, `src/core/collab/net/TlsLink.h`. Suites: ls1, v1100t, ls5.
- **live-sync-takeover-and-addresses** (verified): In a project shared with Live Sync, keys typed on a device after another one had taken a document over are refused at once; before, they waited, and the device could get the document back by itself while the new writer paused, so that the new writer's first keys were refused. The list of projects to join and the question to join try every known address of the other device; before, only the first was tried, so a virtual network adapter on the host could keep its projects out of the list. Files: `src/ui/MainWindowLiveSync.cpp`, `src/ui/MainWindowLiveSync.h`, `src/core/collab/Service.cpp`, `src/core/collab/Service.h`. Suites: v0105a, ls5, v0106b, ls9.
- **translation-helper-german-messages** (verified): The Translation Helper's messages about its work and its notes on the rules (American spelling, your own replacements) are in German in a German program; they were in English before. Files: `addons/translation-proofreading/source/src/Work.cpp`, `addons/translation-proofreading/source/src/Logic.cpp`, `addons/translation-proofreading/source/translations/`. Suites: translator, v0100q.
- **zoom-of-the-inspector** (verified): Every text, button and drop-down list of the inspector follows its zoom; before, the strip of the translation server and the colored buttons of Objects kept their size, and every drop-down list kept its height. The Translation Helper is zoomed as a whole, and where the system gives its font in pixels (Android) its fields have the size of the text around them. Files: `src/ui/Zoom.cpp`, `src/ui/ObjectsUi.cpp`, `addons/translation-proofreading/source/src/Panel.cpp`, `addons/translation-proofreading/source/src/Panel.h`. Suites: v1100z, translator, v0100k, v021, v0211, v0950a.

### Removed
None.

## 2 UI, behavior, file formats, interfaces, protocols

### UI
- **long-texts-and-combined-text** (verified): A very long text with thousands of paragraphs opens, zooms and takes a word into the dictionary about seven to twenty times faster, because its display (spelling marks, zoomed sizes, link colors) is put on in one go and the text laid out once, not once for each paragraph. A Combined Text of hundreds of documents appears about four times faster, because the documents take their places together. What is stored, marked, undone and sent by Live Sync is unchanged.
- **translation-helper-german-messages** (verified): The Translation Helper's messages about its work and its notes on the rules (American spelling, your own replacements) are in German in a German program; they were in English before.
- **translation-helper-hy-mt3** (verified): The Translation Helper's standard model is Hy-MT3 7B by Tencent, which only translates and keeps the meaning of a sentence far more often than the two Qwen3 models (these proofread, go on working until Hy-MT3 is downloaded, with 8 GB of memory a smaller file of the same model is the standard, Hy-MT3 7B small, and below about 7 GB Qwen3 1.7B); its new box Context lets the sentences around a text, in the helper and in the editor, go along with it. The AI Engine is version 1.4 for it: llama.cpp's libllama is back, and its interface has version 4 with a function that lets a language model answer a text. The model runs on the processor only.
- **translation-server** (verified): The Translation Helper can translate on a strong computer of the writer's own: the new program Quillbinder Translation Server runs Hy-MT3 there on the graphics card, always over an encrypted connection and only for devices that were allowed there: the server asks once about a new device and lets it in by its key from then on, from every private network; the device keeps all addresses of the server and tries them. The tool interface is version 1.7 for it, with three new functions at its end (the paired server, the window that connects with it, and its table of the AI engine's kind). The server listens on TCP port 50574 and is found through mDNS while it is on.
- **zoom-of-the-inspector** (verified): Every text, button and drop-down list of the inspector follows its zoom; before, the strip of the translation server and the colored buttons of Objects kept their size, and every drop-down list kept its height. The Translation Helper is zoomed as a whole, and where the system gives its font in pixels (Android) its fields have the size of the text around them.

### Behavior
- **connection-without-a-network** (verified): When a device has no way at all to another one (its network is off), the failed attempt of Live Sync and of the translation server's connection is noticed at once; before, the attempt never came to an end by itself, and the next one waited for it.
- **live-sync-takeover-and-addresses** (verified): In a project shared with Live Sync, keys typed on a device after another one had taken a document over are refused at once; before, they waited, and the device could get the document back by itself while the new writer paused, so that the new writer's first keys were refused. The list of projects to join and the question to join try every known address of the other device; before, only the first was tried, so a virtual network adapter on the host could keep its projects out of the list.
- **long-texts-and-combined-text** (verified): A very long text with thousands of paragraphs opens, zooms and takes a word into the dictionary about seven to twenty times faster, because its display (spelling marks, zoomed sizes, link colors) is put on in one go and the text laid out once, not once for each paragraph. A Combined Text of hundreds of documents appears about four times faster, because the documents take their places together. What is stored, marked, undone and sent by Live Sync is unchanged.
- **translation-helper-hy-mt3** (verified): The Translation Helper's standard model is Hy-MT3 7B by Tencent, which only translates and keeps the meaning of a sentence far more often than the two Qwen3 models (these proofread, go on working until Hy-MT3 is downloaded, with 8 GB of memory a smaller file of the same model is the standard, Hy-MT3 7B small, and below about 7 GB Qwen3 1.7B); its new box Context lets the sentences around a text, in the helper and in the editor, go along with it. The AI Engine is version 1.4 for it: llama.cpp's libllama is back, and its interface has version 4 with a function that lets a language model answer a text. The model runs on the processor only.
- **translation-server** (verified): The Translation Helper can translate on a strong computer of the writer's own: the new program Quillbinder Translation Server runs Hy-MT3 there on the graphics card, always over an encrypted connection and only for devices that were allowed there: the server asks once about a new device and lets it in by its key from then on, from every private network; the device keeps all addresses of the server and tries them. The tool interface is version 1.7 for it, with three new functions at its end (the paired server, the window that connects with it, and its table of the AI engine's kind). The server listens on TCP port 50574 and is found through mDNS while it is on.

### File formats
None.

### Interfaces
- **translation-helper-hy-mt3** (verified): The Translation Helper's standard model is Hy-MT3 7B by Tencent, which only translates and keeps the meaning of a sentence far more often than the two Qwen3 models (these proofread, go on working until Hy-MT3 is downloaded, with 8 GB of memory a smaller file of the same model is the standard, Hy-MT3 7B small, and below about 7 GB Qwen3 1.7B); its new box Context lets the sentences around a text, in the helper and in the editor, go along with it. The AI Engine is version 1.4 for it: llama.cpp's libllama is back, and its interface has version 4 with a function that lets a language model answer a text. The model runs on the processor only.
- **translation-server** (verified): The Translation Helper can translate on a strong computer of the writer's own: the new program Quillbinder Translation Server runs Hy-MT3 there on the graphics card, always over an encrypted connection and only for devices that were allowed there: the server asks once about a new device and lets it in by its key from then on, from every private network; the device keeps all addresses of the server and tries them. The tool interface is version 1.7 for it, with three new functions at its end (the paired server, the window that connects with it, and its table of the AI engine's kind). The server listens on TCP port 50574 and is found through mDNS while it is on.

### Protocols
- **translation-server** (verified): The Translation Helper can translate on a strong computer of the writer's own: the new program Quillbinder Translation Server runs Hy-MT3 there on the graphics card, always over an encrypted connection and only for devices that were allowed there: the server asks once about a new device and lets it in by its key from then on, from every private network; the device keeps all addresses of the server and tries them. The tool interface is version 1.7 for it, with three new functions at its end (the paired server, the window that connects with it, and its table of the AI engine's kind). The server listens on TCP port 50574 and is found through mDNS while it is on.

## 3 Dependencies

- Added: llama.cpp 12808 (tools/get-ai-engine.sh)

## 4 Test cases

- Added: models8, relgate, translator, v1100a, v1100t, v1100z
- Changed: addonentry, deps, ls1, ls3, ls5, stshard, syncserver, v0100c, v0100k, v0100q, v0105a, v061, v0920, v0990b, v0990h
- Removed: none
- Other test files changed: `tests/CMakeLists.txt`, `tests/crashsafe/cs_livesync.cpp`, `tests/crashsafe/driver.cpp`, `tests/fakeqbai/FakeQbAi.cpp`, `tests/server/relay-run.sh`, `tests/test-only-files.txt`

## 5 Test results


| Suite | Result | Note |
|---|---|---|
| addonentry | passed | 25 checks |
| audit1 | passed | 69 checks |
| deps | passed | 79 checks |
| fixes | passed | 35 checks |
| fuzz | passed | 15 checks |
| handover | passed | 47 checks |
| ls1 | passed | 171 checks |
| ls10 | passed | 143 checks |
| ls2 | passed | 90 checks |
| ls3 | passed | 139 checks |
| ls4 | passed | 271 checks |
| ls5 | passed | 282 checks |
| ls6 | passed | 217 checks |
| ls7 | passed | 200 checks |
| ls8 | passed | 145 checks |
| ls9 | passed | 97 checks |
| lsroute | passed | 15 checks |
| lsx | passed | 49 checks |
| m10 | passed | 78 checks |
| m11 | passed | 82 checks |
| m12 | passed | 84 checks |
| m13 | passed | 53 checks |
| m14 | passed | 64 checks |
| m6 | passed | 53 checks |
| m7 | passed | 56 checks |
| m8 | passed | 48 checks |
| m9 | passed | 55 checks |
| mmfmt | passed | 47 checks |
| mmoverview | passed | 54 checks |
| models5 | passed | 174 checks |
| models6 | passed | 61 checks |
| models8 | passed | 13 checks |
| notesplain | passed | 22 checks |
| qb_tests | passed | 392 checks |
| relgate | passed | 84 checks |
| saveas | passed | 58 checks |
| secwatch | passed | 89 checks |
| sticky | passed | 90 checks |
| storyarc | passed | 53 checks |
| stshard | passed | 38 checks |
| syncserver | passed | 44 checks |
| translator | passed | 114 checks |
| ui | passed | 180 checks |
| v0100a | passed | 49 checks |
| v0100b | passed | 37 checks |
| v0100c | passed | 121 checks |
| v0100d | passed | 14 checks |
| v0100e | passed | 85 checks |
| v0100f | passed | 60 checks |
| v0100g | passed | 55 checks |
| v0100h | passed | 34 checks |
| v0100i | passed | 72 checks |
| v0100j | passed | 95 checks |
| v0100k | passed | 39 checks |
| v0100l | passed | 27 checks |
| v0100n | passed | 37 checks |
| v0100o | passed | 66 checks |
| v0100p | passed | 38 checks |
| v0100q | passed | 13 checks |
| v0100r | passed | 22 checks |
| v0100s | passed | 33 checks |
| v0100t | passed | 39 checks |
| v0100u | passed | 35 checks |
| v0100x | passed | 9 checks |
| v0102a | passed | 48 checks |
| v0103a | passed | 57 checks |
| v0104a | passed | 40 checks |
| v0105a | passed | 83 checks |
| v0105b | passed | 29 checks |
| v0106a | passed | 86 checks |
| v0106b | passed | 83 checks |
| v0106c | passed | 9 checks |
| v0106w | passed | 34 checks |
| v0108a | passed | 71 checks |
| v0108b | passed | 42 checks |
| v0109a | passed | 30 checks |
| v0109b | passed | 34 checks |
| v017 | passed | 131 checks |
| v018 | passed | 56 checks |
| v019 | passed | 61 checks |
| v020 | passed | 122 checks |
| v021 | passed | 109 checks |
| v0211 | passed | 90 checks |
| v0212 | passed | 104 checks |
| v040 | passed | 52 checks |
| v0401 | passed | 26 checks |
| v0402 | passed | 89 checks |
| v0403 | passed | 60 checks |
| v050 | passed | 46 checks |
| v060 | passed | 25 checks |
| v0601 | passed | 49 checks |
| v0602 | passed | 15 checks |
| v0603 | passed | 36 checks |
| v0604 | passed | 20 checks |
| v0605 | passed | 34 checks |
| v061 | passed | 69 checks |
| v0611 | passed | 49 checks |
| v062 | passed | 83 checks |
| v064 | passed | 62 checks |
| v0641 | passed | 27 checks |
| v0642 | passed | 47 checks |
| v0650 | passed | 59 checks |
| v0700 | passed | 63 checks |
| v0810 | passed | 43 checks |
| v0811 | passed | 22 checks |
| v0812 | passed | 56 checks |
| v0813 | passed | 99 checks |
| v0900 | passed | 101 checks |
| v0901 | passed | 84 checks |
| v0902 | passed | 62 checks |
| v0903 | passed | 39 checks |
| v0904 | passed | 12 checks |
| v0910 | passed | 41 checks |
| v0911 | passed | 42 checks |
| v0913 | passed | 32 checks |
| v0920 | passed | 106 checks |
| v0930 | passed | 72 checks |
| v0930b | passed | 36 checks |
| v0930c | passed | 19 checks |
| v0930d | passed | 89 checks |
| v0930e | passed | 38 checks |
| v0930f | passed | 50 checks |
| v0931 | passed | 30 checks |
| v0940a | passed | 38 checks |
| v0940b | passed | 87 checks |
| v0940c | passed | 49 checks |
| v0940d | passed | 100 checks |
| v0940e | passed | 88 checks |
| v0950a | passed | 24 checks |
| v0950b | passed | 43 checks |
| v0950c | passed | 129 checks |
| v0950d | passed | 76 checks |
| v0950f | passed | 39 checks |
| v0950g | passed | 33 checks |
| v0990b | passed | 73 checks |
| v0990c | passed | 33 checks |
| v0990d | passed | 82 checks |
| v0990e | passed | 106 checks |
| v0990f | passed | 238 checks |
| v0990g | passed | 61 checks |
| v0990h | passed | 117 checks |
| v0990j | passed | 161 checks |
| v0990k | passed | 82 checks |
| v0990l | passed | 215 checks |
| v0990m | passed | 39 checks |
| v0990n | passed | 131 checks |
| v0990o | passed | 63 checks |
| v1000a | passed | 43 checks |
| v1000b | passed | 49 checks |
| v1100a | passed | 39 checks |
| v1100t | passed | 215 checks |
| v1100z | passed | 46 checks |
| verlines | passed | 20 checks |
| w2 | passed | 21 checks |
| w3 | passed | 10 checks |
| w4c | passed | 5 checks |
| wan1 | passed | 32 checks |
| wan2 | passed | 60 checks |
| wan3 | passed | 83 checks |
| welcdark | passed | 6 checks |

## 6 Coverage gaps

- File without an entry: `THIRD-PARTY.md`
- File without an entry: `docs/i18n/de/manual.md`
- File without an entry: `docs/manual.md`
- File without an entry: `src/core/AiEngine.cpp`
- File without an entry: `src/core/AiEngine.h`
- File without an entry: `src/core/collab/net/Discovery.h`
- File without an entry: `src/core/collab/net/Mdns.h`
- File without an entry: `src/ui/ToolHost.h`
- File without an entry: `src/ui/TranslationServerDialog.h`
- File without an entry: `translations/quillbinder_de.qm`
- File without an entry: `translations/quillbinder_de.ts`

## 7 Known defects

None.

## 8 Changes without description

- `THIRD-PARTY.md` (changed): 391edc98 v1100t: a pairing in the checks ends when the server has the device in its list
- `docs/i18n/de/manual.md` (changed): 391edc98 v1100t: a pairing in the checks ends when the server has the device in its list
- `docs/manual.md` (changed): 391edc98 v1100t: a pairing in the checks ends when the server has the device in its list
- `src/core/AiEngine.cpp` (changed): 391edc98 v1100t: a pairing in the checks ends when the server has the device in its list
- `src/core/AiEngine.h` (changed): 391edc98 v1100t: a pairing in the checks ends when the server has the device in its list
- `src/core/collab/net/Discovery.h` (changed): 391edc98 v1100t: a pairing in the checks ends when the server has the device in its list
- `src/core/collab/net/Mdns.h` (changed): 391edc98 v1100t: a pairing in the checks ends when the server has the device in its list
- `src/ui/ToolHost.h` (changed): 391edc98 v1100t: a pairing in the checks ends when the server has the device in its list
- `src/ui/TranslationServerDialog.h` (added): 391edc98 v1100t: a pairing in the checks ends when the server has the device in its list
- `translations/quillbinder_de.qm` (changed): 391edc98 v1100t: a pairing in the checks ends when the server has the device in its list
- `translations/quillbinder_de.ts` (changed): 391edc98 v1100t: a pairing in the checks ends when the server has the device in its list
