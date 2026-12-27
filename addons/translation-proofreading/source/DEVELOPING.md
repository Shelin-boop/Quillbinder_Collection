# Translation and Proofreading (a Quillbinder add-on): developer notes

A writing-tool add-on for Quillbinder. It began on 2026-11-15 in a repository of its own, written from Quillbinder's
public source alone, and moved into Quillbinder's repository with Quillbinder 0.92.0 (version 1.2 of the add-on). It
is still a project of its own in this folder: its own `CMakeLists.txt`, its own checks, and a copy of the tool
interface it was written against (`third_party/quillbinder`). Quillbinder's build packs it through
`addons/translation-proofreading/stage.sh` (the folder above), with the engine libraries of
`tools/get-translator-deps.sh`; the release workflow builds, signs and publishes it with the other add-ons, and it
is part of the full version. The models are on the releases `models-1`, `models-2` and (1.3) `models-3` of Quillbinder's repository; (2.1) Hy-MT3 7B
comes from its maker's page (a catalog file with a `url`) and runs in the program's AI engine through `src/LanguageEngine.*` and
`third_party/quillbinder/QbAi.h` (Quillbinder's `docs/dev-notes/runtime-and-addons.md`, section "Hy-MT3 7B").
The Windows and Android packages of 1.1 were built from the former repository and are rebuilt here when those
systems are released from this repository.

(2.1, with a program that says 1.7) The writer's own translation server is a third engine in `EngineChoice`: a `LanguageEngine` on the table that
`ToolHost::translationServerEngine` gives, with a model of the type `server` that is in no list and not in the program's model registry. The
prompts, the context and the cutting stay here; the server gets finished questions. `TranslateTool::serverOn()` says whether it is used (the
setting `server` and a paired server). Proofreading, the dictionaries and the word lists never leave the computer.

(2.2, with a program that says 1.8) `TranslateTool` implements `ToolModelStore`: the program's window "All AI Models" lists the four models
(`modelOrder()`, `aiModel()`), and downloads and removes them through `ModelStore`, with the question of `OptionsPage::acceptLicense`. The
options page follows what is done there and the other way round. The dictionary is not in that list. An older program never asks for it.

## Facts the add-on depends on (from the public Quillbinder source)

- Tool interface 1.8 (the functions of 1.3 are used, with 0.110.0 those of 1.7 for the writer's own translation server, and with 0.111.0 `ToolModelStore` of 1.8; 1.2 since 0.94.0, 1.1 before): `third_party/quillbinder/ToolApi.h` (copied unchanged; see its README). Never
  change it; a new Quillbinder interface version would be copied in as a whole.
- Package format and install: Quillbinder's `docs/developer-guide.md`, sections 2, 3, 5, 6 (`packaging/make-package.py`
  writes it). Add-ons with Linux libraries carry `runtime` = `u2404-qt6.12-r1` and `minApp` >= `0.80.0`.
- Quillbinder's AppImage brings Qt 6.12.0 (Core, Gui, Widgets, Network ...) but no TLS plugin: the add-on brings
  `qtplugins/tls/libqopensslbackend.so` of the same Qt (the Speech Transcription add-on does the same).
- `ToolHost::contentDirs("translation-proofreading")` is the add-on's folder (engine, libgomp, icon, TLS plugin);
  `ToolHost::dataDir` keeps the models (`models/<id>/`, with `checked.txt` once every file's SHA-256 matched).
- A command's icon is a theme name only; the add-on's own icon goes on via `setCommandState` (1.1), which also makes
  the action checkable (the window command is "on" while the window is open).
- The plugin must not show symbols the program also has (2026-11-15: both had `qInitResources_resources`, and the
  add-on's catalog was not found in the real program): hidden visibility, `-Bsymbolic`, a resource file with a unique
  name, and `tests/check-exports.sh`.

## Build and checks

    packaging/build-deps.sh                     # once: oneDNN 3.9.1, CTranslate2 4.9.1, SentencePiece 0.2.1
    cmake -S . -B build -G Ninja -DTP_TEST_SWITCHES=ON [-DCMAKE_PREFIX_PATH=/opt/qt/6.12.1/gcc_64]
    cmake --build build
    TP_MODELS_DIR=<files of the release models-1> QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure

Screenshots of the checks go to `build/screenshots` (`TP_SHOTS`): look at them after UI changes. The cloud session has
no Qt 6.12 (download.qt.io is not reachable); Ubuntu's Qt 6.4 is fine for development (a plugin built with an older Qt
loads in a newer one), but releases come only from the workflow "Build" (Qt 6.12.0 via aqtinstall).

## Releases

(Since 1.2 the add-on is released by Quillbinder's release workflow, with Quillbinder. What follows describes 1.0 and
1.1, which were released from the add-on's former repository.)

- `packaging/manifest.json` and `TP_VERSION` in CMakeLists.txt carry the version (make-addon.sh refuses a mismatch).
- A push to a work branch puts the package on the pre-release `test`; a push to `main` publishes `v<version>` once.
  Work on branches and merge to `main` when the writer agrees.
- Models: `models/convert.py` and the workflow "Models" make a model release (`models-1` for 1.0, `models-2` for 1.1)
  and the catalog of all of them (artifact `catalog`, copied into `resources/catalog.json`; each model names its
  release; the add-on checks downloads against it). A published model release is never changed: new or changed models
  get a new release name. A file over 1.9 GB goes up in parts (`...--model.bin.part1`), joined by the add-on.
- The official add-on (signed with the Quillbinder project's add-on key) is built by the workflow "Official add-on" of
  Quillbinder_Collection from the commit named in its `official-addons/translation-proofreading.json`; a new version needs
  a new commit there.

## Windows (2026-11-16, 1.1 for Windows)

- From the public source: Quillbinder for Windows takes add-ons with `"platform": "windows-x64"` (file name
  `<id>-windows.qbpkg`), DLLs without "lib", and brings Qt's TLS plugin itself (Schannel); minApp 0.91.1 (the first
  public Windows version; 0.91.3 knows the add-on key). `packaging/make-addon-windows.sh` writes such a package.
- Every Windows change sits in `#ifdef Q_OS_WIN` / `if(WIN32)`, so the Linux build stays as it was (the Linux 1.1
  package came from 59537a5). `packaging/build-deps.sh` is the Linux recipe and the key of the Linux caches: leave it.
- `packaging/build-deps-windows.sh`: MSVC, static libraries with the DLL runtime (/MD). CTranslate2 4.9.0 forces /MT for
  a static build (one line changed by the script), CMake 4 needs `CMAKE_POLICY_VERSION_MINIMUM=3.5` (cpu_features),
  and CMake on Windows starts the cache with Debug: always `-DCMAKE_BUILD_TYPE=Release`.
- The engine is `qb-tp-engine.dll` with MSVC's OpenMP (`vcomp140.dll`) beside it, loaded with
  `LOAD_WITH_ALTERED_SEARCH_PATH`. The memory guard reads `GlobalMemoryStatusEx`. Windows gives a new thread no
  priority of the one that starts it: only the tool's own thread runs below normal there.
- Paths with letters outside ASCII (C:\Users\Jürgen): CTranslate2 4.9 opens UTF-8 paths itself; SentencePiece takes the
  system's code page, so on Windows the engine hands it the file's bytes (`LoadFromSerializedProto`). The checks run
  with TEMP in "Prüfung Jürgen ß", and set paths in environment variables with `_wputenv_s` (qputenv's bytes are
  taken in the code page there).
- `.gitattributes` keeps LF on Windows: the word lists and the catalog are read line by line. `TP_VERSION` is also a type
  of winnt.h: `windows.h` is included with the macro pushed away. Windows deletes no open file (close before removing).
  The check programs' output did not reach CTest on Windows: they write `build/test-*.txt`, which the workflow prints.
- The Windows job of "Build" puts the package on the pre-release `test-windows`; on main it publishes `v<version>-windows`
  once (never Latest). The official Windows add-on is built by Quillbinder_Collection's workflow "Official add-on for
  Windows" from the `windows` block of the entry.

## Windows 1.2: one of Quillbinder's own add-ons (2026-11-20)

- Since Quillbinder for Windows 0.92.0 the Windows package is built with Quillbinder, as the Linux one since 0.92.0:
  `packaging/windows/win-ci.sh` builds the engine libraries with `packaging/build-deps-windows.sh` into
  `.translator-deps` (`TP_DEPS`; the workflows keep the folder in a cache under that script's hash, without the build
  folders `b-*`), and `packaging/windows/win-addons.sh` configures this project as a release build
  (`-DTP_DEPS_DIR=<deps>/install -DTP_TEST_SWITCHES=OFF`), runs `tests/check-exports-windows.sh` and
  `packaging/make-addon-windows.sh`. The package is `translation-proofreading-windows.qbpkg`; it goes into the full
  version's `full-addons\` and into the Windows release, signed with the add-on key like the project's other add-ons.
- The add-on's own checks (`ctest`, which needs the language models) are not part of Quillbinder's Windows runs, as
  on Linux. They ran for 1.1 on Windows on 2026-11-16; the code is unchanged since but for the version and the
  models' address.
- The entry `official-addons/translation-proofreading.json` and the workflow "Official add-on for Windows" describe
  1.1 from the add-on's former repository; they are no longer the way the Windows package is made.

## Android (2026-11-16, branch `addon/android`, not merged)

- From Quillbinder's Android build (private trial builds, 0.91.3): add-ons with `"platform": "android-arm64"` (tablets)
  or `"android-x86_64"` (emulated tablets), runtime `android-qt6.12-r2`, minApp 0.93.0 (Quillbinder for Android 0.93.0 and later, Qt 6.12.1; `-r1` and 0.91.3 before); Quillbinder for Android keeps
  them in the app's private folder (Android runs no library from the shared storage) and refuses another system's or
  processor's package with its reason. `packaging/make-addon-android.sh <build> <out> <abi> <ndk>` writes the package.
- Every Android change sits in `if(ANDROID)` / `#ifdef Q_OS_ANDROID`; the Linux and Windows builds stay as they were.
- `packaging/build-deps-android.sh`: CTranslate2 4.9.0 with Ruy (oneDNN is for x86 only), SentencePiece 0.2.1, with the
  NDK (r30, 30.0.16248370, the NDK Qt 6.12 is built with, since Quillbinder for Android 0.93.2; r27c before; API 28),
  16 KB pages. The engine links LLVM's OpenMP statically (`-static-openmp`; CMake's OpenMP target
  named `libomp.so`, which Android does not have: its link libraries are cleared). Android's toolchain looks only in
  the NDK's system folder: `CMAKE_FIND_ROOT_PATH_MODE_INCLUDE/LIBRARY BOTH`. The plugin keeps a plain `.so` name
  (`SUFFIX ".so"`) and may need Qt's graphics libraries (libGLESv2.so is the system's).
- The Android job of "Build" builds both ABIs, checks the exports, the libraries each needs and the 16 KB pages, and puts
  `translation-proofreading-<version>-android-<abi>.qbpkg` and `SHA256SUMS-android.txt` on the pre-release
  `test-android`; on `main` it publishes nothing yet (no release for Android before Quillbinder for Android is public).
- Seen working (2026-11-16, Quillbinder's system test on an emulated tablet, Android 14, x86_64): installed, loaded at
  the next start, its Options section, a model taken from a folder, "Das Haus ist alt und das Wetter ist schön."
  translated to "The house is old and the weather is nice." in 41 s (the first run, loading included). Not tried: a
  real tablet (arm64), the speed there, the proofreading models.

## 1.3: a word on its own, Swap, English to German (2026-11-23, to-do item 23)

- **Why** (what a writer saw): the large model (opus-mt-tc-big-gmw-gmw with `>>eng<<`) gave "Eriksson" for "erlebt", with
  "Other translations: Irving, O'Hara, ...". Causes found in the code: the panel's second row set only `corrector`
  while the translation reads `translator`; `seq2seqAlternatives` lets the model finish each of its likeliest first
  pieces (names with the large model: a sentence's first piece is mostly a name or a capital); the word pane's list
  was beginnings of other wordings. All three are gone for single words.
- **One word** (`Panel::runSingleTranslation`, `computeSingle` in a worker thread): German to English: the German
  dictionary (`src/Dictionary.*`), classes and meanings; English words per meaning are shown as they are (the dictionary
  note); a class with no English word at all, and a word the dictionary does not have, go to the small model: `frameFor`
  ("zu fluchen", "der Fluch", "Das ist schön") and `unframe` cut the frame off the answer. English to German: WordNet's
  classes (`englishMeanings`, `resources/en-glosses.tsv`) are the frames ("to curse", "the curse") for the reverse small
  model. A single English word being proofread gets the same meanings (`finishSingle`); no WordNet entry: a chat model
  (Qwen3 4B, else 1.7B) writes the meaning in the slot `corrector`, with a warning (`requestChatMeaning`).
- **Dictionary file** (`Dictionary.h` describes it; `tools/make-de-dictionary.py` makes it from kaikki.org's extract of the
  English Wiktionary: German entries with English glosses; I chose that extract because its glosses are English
  words, which "English words per meaning" needs): sorted lines, binary search, qCompress form. The catalog entry
  `wiktionary-de` has type `data`, `askLicense` (the license dialog before the download) and files named by `filePath`.
  A catalog file with a sum that starts with `PLACEHOLDER` is "not published yet" (`downloadProblem`).
- **The small model**: catalog flag `forWords` (false only for `opus-mt-big-de-en`); `TranslateTool::wordModel(kind)`.
  A text of up to three words (one run, other translations, the way back) takes it; none installed: a note offers it.
- **Directions**: `Panel::Direction` (`Proofread`, `DeToEn`, `EnToDe`); kinds and slots are `corrector`, `translator`,
  `translator-en` (the setting of each is the key of that name; `chosenModel`); the task list has "Translate English to
  German"; Swap sets the task to the other direction and runs the result as the new input; Translate back runs the reverse
  model on the result (`m_back`, cleared by `textChanged`). English rules (American spelling, curly quotes) are not
  applied to German (`rulesForRun`). The chat models are not in `translator-en` (the catalog lists only the OPUS model
  for it), though `systemFor("translate-de")` is there for them.
- **Other translations** (short texts of at least two words, one sentence): `EngineInterface::variants` (one run with
  several hypotheses), names dropped by `hasStrangeName` (a capitalized word not at a sentence's start, not in the word
  list, not in the source).
- **Checks without models**: `tests/word_tests.cpp` (ctest "words") with `tests/FakeEngine.h` (stand-in engine, set with
  `TranslateTool::setEngineForTest` in test builds) and a catalog of its own (`TP_TEST_CATALOG`, files of the declared
  size); `logic_tests` reads the real `en-glosses.tsv`, a small dictionary, and the extract that the tool's selftest
  writes (ctest "dictionary-tool", "dictionary-reader"). `ui_tests` (real models) lost its checks of the model's other
  words in the word pane. `UiTests::memoryGuard` depends on a model loaded by the checks before it (CoEdIT Large): without
  `TP_MODELS_DIR` it fails (it did before 1.3, too).
- **Data**: `.github/workflows/translator-data.yml` (push of a `linux/0.93.0*` branch that changes it or `models/convert.py`
  or `tools/make-de-dictionary.py`) downloads, checks the pins (revision and SHA-256 or git ids of the model's files),
  converts, builds the extract, and uploads to the release `models-3`, which it creates once; it does nothing when the
  release has the files. The job `build` has no write permission. After the run, the artifact's `catalog.json` gives the
  sizes and sums for `resources/catalog.json` (until then they are `PLACEHOLDER`).

## 1.4: lone words in both directions, German capitals, a notice, unloading (2026-11-25, to-do items 57, 58, 72, 78, 89)

- **Why "Automatic" corrected a lone German word**: `directionFor` (Automatic) asked `detectLanguage`, which counts words of two
  short lists and umlauts; a lone lower-case German word that is on neither list (and has no umlaut) counted 0 to 0 and was
  "English", so the proofreading model ran and the output repeated the word. Now a lone word that `knownWord` (the English
  word list) does not know and the German dictionary does is German (`directionFor` is a member since 1.4; it loads the
  dictionary through `ensureGermanDictionary` in the main thread, once). Without the dictionary a lone unknown word is still
  proofread. `detectLanguage` itself is unchanged (it judges texts).
- **Both forms**: the dictionary's `lookupGerman` already gives every class (verb `fluchen`, noun `Fluchen`). A word the
  dictionary lacks goes to the small model in the form as typed and in the other form (first letter's case turned), the
  second answer as a class of its own (`DictClass` without `pos`).
- **Similar German words** (`reverseLookupGerman`, Dictionary.h): one linear pass over the loaded file (L lines), matching the
  English words of each meaning (case and a leading "to " ignored) against the English word and its WordNet synonyms of that
  class (at most 25 words); sorted by rank (the word itself first), position of the meaning, headword; the translation itself
  is left out (its article or "zu" cut off). No new data file; the pass runs in the worker thread of `computeSingle`. Without
  the dictionary: one line in the note (`SingleWord::note`).
- **Capitals** (`correctGermanCapitals`): only in the copy that goes to the model (`Unit::modelInput`; `Unit::original` stays).
  A word is capitalized when all its dictionary entries are nouns or names with a capital headword; when it is a noun and
  something else, only right after an article or a preposition with an article, unless the next word is a noun itself (then
  it is an adjective: "der alte Mann"; the brief did not say this, without it every adjective that is also a noun would be
  wrong). Words next to a hyphen and single letters are left alone.
- **Duplicates**: `filterAlternatives` and the variants of a short text compare in lower case (also against the main
  translation); the first one, the higher ranked, stays.
- **"number" read as "numb"**: `baseFormsIn` skips the adjective rules (-er, -est, -ier, -iest) when the word is an entry of
  WordNet. The thesaurus lists only words that have synonyms, so "is an entry" asks the glosses (`isWordNetEntry`, every lemma).
  The exception list ("better" gives "good") still works. A noun such as "walker" no longer shows the words of "walk".
- **The word pane**: no "Spelling" line when the word comes from the output (`m_infoContext`).
- **The notice** (`Panel::missingParts`, `updateNotice`): a frame above the controls (both layouts), shown when the model of
  the direction now (or any model, for "Automatic" without text) or, for a translation, the German dictionary is missing; its
  button is `TranslateTool::showOptions` (the host's `showOptions`, which opens the add-on's page).
- **Unloading** (`TranslateTool::touchEngine`): the timer is `unloadMinutes` (setting, 15 at first, 0 = never; in the options
  under Speed); it unloads only the slots that are loaded and then emits `modelsUnloaded(message, 5000)` with the text
  "Model unloaded, RAM usage minimal". With tool interface 1.2 (Quillbinder 0.94.0; `third_party/quillbinder/ToolApi.h`
  is the program's header of that version) it also calls `ToolHost::showMessage(message, 5000)` when `apiVersion() >= 120`
  (the program shows it under the binder); in a program with 1.1 only the signal says it. Test builds: `TP_TEST_UNLOAD_MS` sets the waiting time.
- **Placeholders**: Qt's placeholder text of the three fields was replaced by a word-wrapping label over the viewport
  (`WrappedPlaceholder`); the panel's width cannot go below its layout's minimum (about 390 px in the inspector), the label
  wraps at whatever the field has.
- **Checks**: `word_tests` (stand-in engine; `FakeEngine::alternativeList` is new) and `logic_tests` have the new checks;
  `ui_tests` (real models) is unchanged and was not run here (no models). A late "variants" call of a run is recorded
  after `clearCalls`: wait for `variantsPending()` first.
- The add-on's texts have no German translation file (they are English only; Quillbinder's quillbinder_de.ts has none of
  them), so none was added.

## 1.5: Translation Helper, eleven languages (2026-11-26, to-do items 101, 102)

- **Name and notice.** The add-on is called Translation Helper (the id stays `translation-proofreading`); the window
  carries a fixed line (a label under the controls): "This tool gives suggestions only. Its translations are not
  precise: check each one, which needs a working knowledge of both languages." The same sentence is in the manifest's
  description and the manual. The correction of a single word is shown as a suggestion.
- **Languages.** `src/Languages.*`: the eleven languages (code, English name through `tp::Languages`, native name),
  `stepsFor(from, to)` (one step to or from English, two for a pair without English), `modelIdFor(step)` =
  `opus-mt-<from>-<to>`, `dictionaryIdFor(code)` = `wiktionary-<code>`. The panel's task "Translate" has two drop-down
  lists (objectNames `tpFromLanguage`, `tpToLanguage`; the choice is the settings `langFrom`, `langTo`, German to
  English at first, so 1.4 keeps working). A pair runs its steps in one worker thread; the middle text is cached.
- **Models.** `models/convert.py` `PAIRS_4`: 18 OPUS-MT models (to and from English for nine languages) with the
  Hugging Face revision, the license from the model card and the pins (SHA-256 of the LFS files, the git blob id of the
  small ones). Polish from English uses the West Slavic model with the token `>>pol<<`, Portuguese to English the
  Romance model, English to Portuguese and to Turkish the tc-big models (`>>pob<<` for Portuguese). The catalog entries
  (`resources/catalog.json`) are placeholders (size 0, sha256 `PLACEHOLDER-...`, "not published yet") until the workflow
  has run: it writes the catalog of the release (`convert.py --assemble`) and the sizes and sums are copied from its
  artifact.
- **Dictionaries.** `tools/make-dictionary.py <code> <jsonl> <legal> <out>` builds the dictionary of a language from the
  kaikki.org extract (header `#qb-<code>-dictionary 1`, the same L/F lines as the German one, which `make-de-dictionary.py`
  still builds). `src/Dictionary.*` keeps one dictionary per language. Release `models-4` is built by
  `.github/workflows/translator-data-4.yml` (push to `linux/0.95.0*` changing it, or by hand); a language whose extract
  cannot be fetched is left out and gets the model's translations only.
- **Texts.** `translations/tp_<code>.ts` (ten languages) are compiled into the add-on (`tp_<code>.qm` in the qrc). The
  tool interface has no language call, so `installTranslations()` reads `QB_LANGUAGE`, then the program's setting
  `app/language`, then the system language; English needs none. After a change of a text: `lupdate src -ts
  translations/tp_<code>.ts -locations none`, translate, `lrelease` (the check `languages` fails on an unfinished text or
  a lost placeholder).
- **Checks.** `tests/lang_tests.cpp` (suite `languages`): the eleven languages, steps and the pivot, the drop-down
  lists, the real catalog, the notice line, the new name, the translation files, the language switch.
  The options text of a model without a memory need showed "%5</a>%6" (the numbering skips %3); fixed.

## Things learned (2026-11-15, 1.1)

- Chat models (Qwen3): CTranslate2's `Generator`, the prompt in ChatML (`<|im_start|>system ...`), the system message as
  `static_prompt` (its state is cached, so live work pays for it once); Qwen3 1.7B needs an empty `<think>\n\n</think>`
  after the assistant's start (thinkTags), Qwen3-4B-Instruct-2507 none. `src/engine/Bpe.cpp` is the byte-level BPE of
  their tokenizer.json; the logic checks compare it with the model's own tokenizer (`tokenizer-check.json`, made by
  `models/convert.py`): the same pieces for every sample, the whole chat prompt included.
- `max_length` of a generation with `return_alternatives` counts from the start (static prompt and prompt included);
  without alternatives it counts the new pieces only.
- Both slots share one loaded model (a Qwen model chosen for proofreading and translation is loaded once).
- The memory guard: `memoryProblem` (catalog `memoryMB` against /proc/meminfo); the checks fake the computer with
  `TP_TEST_MEMINFO_MB=total,available` and a catalog with `TP_TEST_CATALOG` (test builds only).
- `keepDialogue` (Logic.cpp) puts the writer's quotation marks back after any model; then the curly-quote rule turns
  them from their places. The UI checks switch live work off (setting `live`) except in `liveTyping`.
- A click in the result waits for the double-click time (a double click shows the word in the information area, not
  the menu); links (the suggestions under a single word) come through `QTextBrowser::anchorClicked`.

## Things learned (2026-11-15)

- Beam 2 let CoEdIT Large turn "bellow" into "downstairs"; the default is beam 4 ("Careful": 6). With oneDNN's
  numbers it still says "downstairs" there (Python's build with Intel MKL said "below"); the checks accept either.
- CTranslate2 goes wrong when it continues straight from an alternative (Marian models): other words are found in two
  steps (one decoding step for the candidates, then each sentence finished on its own).
- Curly quotes in the input made CoEdIT double a word; the models get plain quotes, and the rules put curly ones back.
- oneDNN's assembler stub has no stack note: link with `-z noexecstack`, else newer systems refuse the engine.

## 1.6: the program's model registry (2026-11-27, to-do item 126)

- Tool interface 1.3: `TranslateTool` also implements `ToolModels::unloadModel`. With a host that says 1.3 or later
  (`hostHasRegistry()`), `engine()` gives a `RegisteredEngine` (in `TranslateTool.cpp`) around the real engine: each load asks
  `requestModelLoad("translation-proofreading:<catalog id>", ...)`, then `modelLoaded` (or `modelUnloaded` when it failed),
  `run` and the like call `modelUsed`, an unload calls `modelUnloaded`, and `modelMessage(true/false)` wraps each change. A
  model held by two slots has one entry. `unloadModel` answers false while a panel is busy, else frees the slots that hold the
  model (the program takes it off its list).
- With 1.3 the cores are `aiThreads()`, the own unload timer and the own memory check are off, and the options page shows a
  text that names File > Options > General > AI Models instead of the two fields. With a 1.2 host everything is as in 1.5.
- Checks: `tests/lang_tests.cpp` (`registryWithAnInterface13Host`, `settingsPageByInterface`, `interface12KeepsTheOldWay`);
  `tests/FakeHost.h` has a small registry of the program (set `version` to 130) with the idle rule at a short time.
- CTranslate2 4.9.1 in the Linux engine (`packaging/build-deps.sh`); Windows and Android recipes stay at 4.9.0.
