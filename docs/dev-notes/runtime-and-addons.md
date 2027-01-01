# Runtime (Qt, FFmpeg), add-ons, tool interface, release files

Moved out of `CLAUDE.md` on 2026-11-15 (the index there lists every file); sections newest first. Search with grep and read only the section a job needs. A job adds its notes here as a new section at the top.

## 0.114.0: the engines as parts, one place for the models (`src/core/Addons.*`, `src/ui/AiModelList.*`; tool interface 1.9)

- **Why** (the writer, 2026-12-30): the program's options still had the ways of the time when everything was an add-on to download. Install the
  Engine and Install Again asked for packages that are not published any more since 0.107.0 (404); a model window opened behind the modal options.
- **Bundled parts** (`addons::bundledIds`): `ai-engine`, `handwriting-engine`, `media-extra-formats`, `transcription-model`, `voice-engine`; their
  packages lie in the AppImage under `usr/share/quillbinder/full-addons` (`bundledFolder`, for the checks `QB_BUNDLED_ADDONS`). A package is found by
  the id in its manifest, never by its file name. `isPart` is true for them once this program installed them: a tick, no Remove.
- **Put back**: `isIntact` compares every file of the installed manifest with its size (not its checksum: this runs at each start). `bundledMissing`
  lists what this copy of the program carries and does not have in order; `bundledDue` is the same, but empty after two failed tries in one version;
  `putBundledBack` installs them and keeps the state on/off. Called by `main.cpp` at the start, by `AiEngineBar` when its page opens
  (`AiDownloads::installEngine`, in a thread) and by `repairParts`. An installed part is replaced only when its **version number** differs: a new
  engine needs a new number in its manifest.
- **`AiEngineBar`** has no button and is hidden while the engine is in order; **`AiDownloadRow`** is the one line with one button of a function's page
  (several models one after the other, progress, Cancel, the reason of a failure); **`AiModelList`** is the list in the options.
  `OptionsDialog::showAiModels(parent, model)` turns the open options to it, or opens them: never a second window.
- **Tool interface 1.9**: `ToolModelFiles` (IID `org.quillbinder.ToolModelFiles/1.9`), beside `ToolModelStore`: `aiData()` names what is no AI model (the
  dictionary), `importAiModel(id, folder)` takes the files of a model from a folder; its end comes with `finished`. A `Command` with the
  place `ai-models` gets a button below the list and is in no menu (Transcription Model...). `ToolHost::apiVersion()` says 190.
- **From a folder**: `AiDownloads::importFolder` takes a file under its own name or under the name of its release asset, checks size and SHA-256 and copies it;
  nothing in the folder is changed.
- **Updates of the old kind** (a `.qbpkg` with the program, up to 0.106): the windows refuse them, and `pruneOldVersions` removes those in `core/`
  that are not newer than the program (only as the AppImage's own program, only folders whose names are versions). `Launcher` still knows how to start one.
- **Not published any more**: `tools/download-page.py` lists only official add-ons that are not parts of the program.

## 0.111.0: the models of add-ons in "All AI Models" (issue #104; tool interface 1.8, `src/ui/ToolAiModels.*`)

- **Why**: the window and the line "x of y models are downloaded" read `core/AiCatalog` only; the Translation Helper keeps its models itself
  (its catalog, its `ModelStore`, its folder), and no interface named them to the program.
- **Interface**: `ToolModelStore` (IID `org.quillbinder.ToolModelStore/1.8`) with the struct `AiModel`, implemented by the tool beside `ToolModels`
  and `ToolLicenses`. `ToolHost` got no new function, `apiVersion()` says 180. Both ways tried with the real plug-ins: helper 2.1 in this
  program (no such interface: `ToolAiModels::outdated()` names it, the window says so below the table), helper 2.2 in a probe built with
  0.110.0's header (loads and works; nobody asks for the interface). The struct is given by value and never changes.
- **`ToolAiModels`** gathers the models of all loaded tools. A key is `<tool id>:<model id>`, as in the registry of loaded models; no id of
  the program's catalog has a colon. A tool whose add-on is switched off is left out at once, although it stays loaded until the next start.
  "Too old" is a tool with `ToolLicenses` (it brings models) but without `ToolModelStore`.
- **The work stays the tool's**: download (one at a time per tool, going on where it stopped, the check of the files), the license question and
  removing are `ModelStore`'s and `OptionsPage::acceptLicense`'s. The window and the helper's page follow each other through the signals
  `progress`, `finished`, `changed`. `ModelStore::download` tells the start with a progress of 0, or the other side saw it with the first piece only.
- **Not listed**: the dictionary (no AI model; its download is not reported either), and an add-on's models in the window that a page opens for
  one function (`AiModelWindow` with kinds).
- **"Does not fit"**: the window's own rule (80 % of the memory) and the helper's (75 %) both count; where the helper would refuse the download, the
  window says so and why. Sizes are in GB of 1024, as for every model of the window; the helper's page counts in 1000 (4.8 and 5.1 GB are the same file).
- **Windows and Android**: the same `ToolApi.h`, `ToolAiModels.*`, `AiModelWindow.*` and helper 2.2. A loaded model's file cannot be
  deleted on Windows: `TranslateTool::removeAiModel` has to unload it first there (on Linux the memory is given back at the next unloading).

## 0.110.0: the writer's own translation server (`translation-server/`, `src/core/translation`, tool interface 1.7)

- **Why** (the writer, 2026-12-24): weak devices let a strong computer at home translate; a program of its own with a short setup, the firewall
  and a symbol in the taskbar; always encrypted, also at home: there is no switch for that, and none is to be added.
- **Parts**: `src/core/translation/Wire.h` (port 50574, message names, limits), `ServerLink` (the device's side, one for the program,
  `ServerLink::instance`), `NamedKeyStore` (a key of its own in the key store); `translation-server/src`: `ServerCore` (listens, pairs, takes
  questions in turns), `EngineWorker` (loads `libqbai` as the program does; model in the memory only while it is used), `Firewall`,
  `Autostart`, `ServerKeys`, `ServerWindow`, `AllowDialog`. TLS, the pairing's exchange, the peer store and the search in the network are Live
  Sync's classes (`src/core/collab/net`), with a service name (`_quillbinder-ts._tcp`), a folder (`translation-server`) and keys of their own:
  a device paired for the one is not paired for the other.
- **What goes over the line**: finished prompts and the answers. Nothing is written to a disk or a log on the server. It refuses addresses
  that are not of a private network, devices that are not paired, too long texts and more than a few waiting questions of one device.
- **Letting a device in** (the writer, 2026-12-24, after trying it: the six digits are too much; "Allow this client? Yes/no"; once allowed,
  always let in, from any network). The exchange over the line is Live Sync's (`Pairing.h`), but nobody compares its code: the device's
  **Connect** is its yes, the server shows the device's name and address, and `ServerCore::answerDevice` is the server's. What that gives up:
  the proof that nobody sits between the two at the first connection. So the question says to allow only a device that is being
  connected just now, one question stands at a time (PAIRING_BUSY), five come in ten minutes at most (PAIRING_LIMIT, `PairingWindow`), it ends
  after two minutes, its buttons are off for the first 0.7 s and Enter answers nothing. The server can be asked whenever it is on.
- **A device that is known is never asked about**: the server knows it by its key (`TrustPolicy::pairsAgain`), also when the device forgot the
  server and pairs again; before, the server treated it as connected and the pairing never came to an end. An address typed in for the
  server one has already is first tried with the key (`ServerLink::pair`), so it needs no question either.
- **All addresses**: the server tells its private addresses at every connection (`TS_STATE`: `port`, `addrs`), the device keeps up to seven
  beside the one that worked last (`server.json`: `others`) and what discovery finds. It dials the last one, after 1 s the next, then one
  every 0.25 s, side by side; the first that proves the server's key is taken. Tried with network namespaces: at home, through a router's
  VPN, through a VPN with addresses of its own, home again.
- **Carried into another network while connected**: nothing says that the old connection is dead, and a question waited up to 25 s for it
  (`silentMs`). The first question after a pause of 1 s now asks for a sign of life too (`TS_PING`); after 3 s without one the connection is
  given up and the server looked for at all its addresses.
- **No way to the address at all** (no network): `connectToHost` fails inside the call, before anybody can hear it, so `TlsLink::connectTo`
  tells it once more through the event loop. Without that a translation waited for ever, also after the network was back; Live Sync uses
  the same call. Check: `ls1`, `v1100t`.
- **Pitfall**: a `TlsServer` that is switched off lives on for 0.3 s with its links, which look into the peer store: `ServerCore` ends them itself
  before the store goes (a crash in v1100t in two of three runs).
- **To the add-on the server is an engine** (`qbai_api`, version 4): `translationServerEngine()` returns a table whose `load` always succeeds
  and whose `answer` waits for the server; Stop, a lost connection and a server that is off end the wait with a sentence. So the helper's
  code for prompts, context and long texts is the same for both.
- **Found with the packed program (2026-12-24)**, each with a check in v1100t: a keyring that was never set up let the server not start (its key
  goes to `server.key`, readable for the user only, as when there is no key store; a key that is in the store is never replaced because the
  store does not answer once); an address found in the network ended the attempt at the working one (the address of the last time has a
  second alone, and is tried again at the end); the line under "On" still asked for a device after the first one was paired.
- **AppImage**: `translation-server/packaging/build-appimage.sh`. It brings OpenSSL 3, which the program's AppImage takes from the system: a system
  may have only a later one. It is used for the download of a model only; the connection to the devices is Botan's.
- **On a release** the server's AppImage lies beside the full version of the program (`release.yml`: the folder `tserver`, never `dist`, whose one
  small AppImage the later steps look for). `tools/update-feed.py`, `release-notes.py` and `download-page.py` know it by the start of its
  name, `Quillbinder-Translation-Server`; the update file leaves it out. The server has no check for updates of its own.
- **A firewall**: firewalld (`--add-port=50574/tcp` and `--add-service=mdns`, for now and for good) and ufw, through pkexec, only on the
  button. GNOME shows no symbols in its bar without an extension: the window then stays as an entry in the taskbar.
- Not in the first version: a computer outside the home network (a private network such as a VPN works by its address), Hy-MT3 30B.

## Hy-MT3 7B in the Translation Helper (add-on 2.1); AI Engine 1.4, libqbai version 4

- **Why**: the writer's report of 2026-12-23, "Wie kann es dir so egal sein?" -> "How could it matter to you so much?". The cause is
  the size and kind of the Qwen3 models, not the 8-bit weights or the prompt. Sentences with a wrong meaning on two lists of 60 and
  30 (German and English, many idioms; judged by hand): Qwen3 1.7B 24 + 17, Qwen3 4B 19 + 13, Hy-MT3 7B Q4_K_M 3 + 3, IQ2 5 + 4,
  TranslateGemma 4B 9 + 13. The writer made it the standard model (2026-12-23), for 0.110 on all three systems.
- **Which model works** (`TranslateTool`): `chosenModel` is the setting `model`; empty means `standardModel`: Hy-MT3 7B, else Hy-MT3 7B
  small, whichever leaves 3.5 GB of the computer's memory beside it (`roomBesideOthers`: about 9 and 7 GB), else Qwen3 1.7B, also when the
  program has no AI engine. With no choice made and only the small one downloaded, that one stays. `helperModel` is the one
  that works now: another downloaded one while the chosen one's files or the AI engine are missing; `missingForChosen` is the line that
  says so. The add-on 2.0 wrote `qwen3-1.7b` into the settings without being asked, so the update (`settingsVersion` 3) empties exactly that
  value. Downloading a Qwen3 model beside a downloaded Hy-MT3 does not choose it: it is for the proofreading.
- **License**: Hy-MT3 is Apache 2.0 (LICENSE.txt at the pinned commit). The older Hunyuan-MT-7B and HY-MT1.5 leave out the European
  Union in theirs: never use them (suite `translator` looks for them in the catalog). The files come from Tencent's page at a fixed
  commit (`url` of a catalog file; the size and SHA-256 are checked as for every download); nothing is hosted by the project.
- **The engine**: CTranslate2 does not know the model, so llama.cpp's libllama is back in the pack `aiengine` (tag b12808, whose copy
  of ggml is the pack's ggml: `scripts/sync-ggml.last`, checked by the recipe). `engines/qbai/language.cpp` is all of it; libqbai's
  interface has version 4 with the kind `QBAI_LANGUAGE` and the function `answer`. The add-on links nothing: `LanguageEngine` calls the
  table of `ToolHost::aiEngine(4)`, `EngineChoice` puts it beside CTranslate2's engine, one slot, one model in the memory.
- **Memory**: `load_mode NONE`, not mmap: the processor modules rearrange most weights into memory of their own, and with a mapped
  file both stand in it (9.7 GB measured, against 5.35 GB). A file with 1 to 3 bits a weight is not rearranged, so it is mapped
  (`staysAsItIs`). The context starts at 1024 pieces (130 MB less memory than 2048 with Hy-MT3 7B small: 3.21 GB instead of 3.34) and grows to 8192.
- **Speed** (4 cores of a Xeon at 2.1 GHz): 0.28 s a piece, about 1.6 s for a prompt of 40 pieces, 2.5 s a short sentence, up to 8 s a long one. The part a
  prompt shares with the one before is not worked out again (sequence 0). Processor only: the interface takes a device, the add-on
  passes 0; a graphics card is a later step.
- **Asking**: the forms of the model card, one turn of the user, no system message (`askTranslation` in `Work.cpp`). The template is
  put around the text by libqbai, the text is cut into pieces as plain text: a template word in it stays text.
- **Context** (`translateLines` in `Work.cpp`): the units go to the model as lines, between the lines around them, and the answer
  begins with what the lines before were translated to (`qbai_answer_params::begin`) and ends after the lines wanted (`lines`). So the
  model continues its own translation: "der Brief ... Er war in Eile geschrieben". Up to 60 words go together, which takes no longer than
  one by one without context (2.5 s a line on 4 cores); 40 words before, 15 after. The model card's form with
  "[Background Information]" was tried on the same 50 lines of story text and dropped: into English it did nearly as well, into German the
  pronouns did not follow the noun ("Es" for the letter), and it took 2 to 4 s more a line. When the number of answer lines or a
  line's length does not fit, each line is asked for on its own (`lineFits`). From the editor: `textAround` looks for the helper's text
  in `ToolHost::editorView()`, the place nearest to the cursor; the lines before it are translated once and kept in `ResultCache`.
- **What the context does to a text it does not belong to** (the 90 test sentences in their lists, each between strangers; judged by
  the project): 4 wrong against 6 without context. Four that were wrong became right ("seit ihr Vater gestorben war" is no longer
  "his father"), two that were right became wrong: "Wie kann dir das nur so egal sein?" ("How can this just be so indifferent to you?")
  and "Dir ist wohl nicht zu helfen." ("... nothing you can do about him"). On running story text nothing became worse.
- **Asterisks**: the model may set them around a word it stresses ("I don't want to *not* see you"): barred as the dashes are, for a
  text that has none (`RunOptions::banStars`).
- **Single words** go with their language named (`askWord`): "lief" alone came back as "love".
- **Style**: Correct + Novel (the settings at the start) name no style. "Literary prose" in the prompt made the model choose rarer
  words ("It was weary" for "Es war müde"). Eight hard sentences with the other settings: Formal 8 right, By meaning 7, Informal 6
  ("Er will nichts gehört haben" became "never wanted to hear"); the style named inside the plain form did no better.
- **Proofreading** goes to Qwen3 (4B, else 1.7B): `TranslateTool::proofreadingModel`, `resolveRequest`.
- **The AI engine's line** on the options page is `ToolHost::aiPanel({})`: with no kinds it gives the program's `AiEngineBar` alone.
  `languageEngineInstalled` looks for `*llama*` in the package's `lib`, so that an engine of before 1.4 counts as too old.
- **Not done**: the pack `aiengine` of the new recipe (deps.yml) with its line in `tools/deps-packs.txt`; until then `get-ai-engine.sh`
  builds from source. The small file's speed on a tablet is not known.
- **The project's own copy of the small file** (the writer's decision of 2026-12-23): the release `models-8`, made by
  `.github/workflows/models-8.yml` (a push to a branch `models-8/**`, or by hand once it is on `main`): the file and Tencent's license at
  their pins (`tools/models/models-8-sources.json`), cut in two parts by `tools/models/copy-model.py` (a file of a release may have less
  than 2 GiB), the license file with a note of who changed what before it (`models-8-license-head.txt`), `catalog.json` last. The entry of the
  add-on's catalog has the release and the `files` of that `catalog.json`. Tried with the real file and
  `TP_TEST_CATALOG`, `QB_TP_MODEL_SOURCE`: killed at 0.9 and 2.3 GB, resumed both times, joined with the right SHA-256.
- **Hy-MT3 7B small** (2026-12-23, for the writer's tablet: 8 GB, Android 16): the same lists without context, judged by the project,
  file / memory / wrong of 90 / seconds a sentence of story text on 4 cores: Q4_K_M 5.1 GB / 5.4 / 6 / 2.5; Q3_K_M 3.8 / 4.0 / 5 / 2.7;
  **IQ3_XXS 3.0 / 3.3 / 7 / 4.0**; Tencent's own IQ2 3.9 / 4.2 / 9; Hy-MT3 1.8B Q8 1.9 / 2.2 / about 26 (it turns meanings around: "Mir ist
  nicht egal" became "It doesn't matter to me"). Story text with context: IQ3_XXS and Q3_K_M as good as Q4_K_M. Mapped, IQ3_XXS holds
  0.4 GB of its own (3.2 GB read into memory), at the same speed; the rest are clean pages of the file, which the system may drop: Android
  17's limit counts none of them ("AnonSwap"), Android 16 has no limit per app. With 3.6 GB allowed it ran at full speed, with 3.1 GB no
  sentence was done in 40 s, so `memoryProblem` still asks for all of `memoryMB`, without the 1 GB beside it (`mapped` in the catalog).
  For the Windows line: a mapped file cannot be deleted there, so **Remove** has to unload the model first.
- `Work.cpp` asked for its German texts under the context `tp::Work`, the file has them under `tp`: they were English up to 2.0. Suite
  `v0100q` compares the names.
- **DeepL is not part of the program** (the writer's decision of 2026-12-24): a way with a key of DeepL's API was built for 0.110 and taken
  out before any release, because such a key is too technical and its paid plan too expensive for authors; signing in with a DeepL account
  was dropped the same day. The code is in this branch's history (21b77d03, ffde5519).

## 0.106.2 rc8: a sentence without speech is made again (item 221); every voice's loudness (item 275)

- `readaloud::synthesizeSentence` (ReadAloud.*) is how Read Aloud makes one sentence: when the take has less speech than
  `leastSpeech(text)` (0.05 s a word, at least 0.1 s; `speechSeconds`: 10 ms frames above -40 dBFS as the voice's gain will play
  them), it is made again with another seed (a fixed seed gets `+ 7919 * take`, so a fixed reading stays the same), at most twice,
  and the take with the most speech is kept. The speed test makes one take. The real-voice check `v0106c` calls the same function.
- Found by `v0106c` with the real models: Qwen3-TTS 0.6B Spanish "Sí." without any speech, Portuguese Female 1 with several
  sentences without speech; Pocket TTS Dutch "Ja." with 0.13 s.
- **Take 4, the clip alone**: with Qwen3-TTS 1.7B, "Yes." / "Ja." / "Sí." after the clips of five voices, and five of six
  sentences after Portuguese Female 1's clip, came back with no samples at all, with every seed (`QB_V0106C_DIAG=1` prints each
  take's length and peak). The same sentence with the clip but without its text (`ai::Voice::clipText` empty: qwentts.cpp then
  takes only the speaker embedding of the clip, no reference codes) gave speech every time. So a voice with a clip text gets a
  fourth take that way, with the first seed. Reading the short sentence together with its neighbour was measured too and is
  worse: "Ja." added 0.03 s of speech to its neighbour (it was swallowed). The fake engine's `QBAI_FAKE_EMPTY_WITH_CLIP_TEXT`
  gives nothing for a voice with a clip text (`v0100c`).
- **The clips are not the cause**: the neutral clips (e3x3) of the Portuguese and English style packs were written down with
  whisper.cpp v1.9.6 and large-v3-turbo (2026-12-14, on a test VM): each says the pack's text word for word (only commas
  differ). Their lengths (10 to 16 s), the silence before and after (0.02 to 0.75 s) and their peaks show nothing that sets the
  failing ones apart. Why Qwen3-TTS stops at once after them is in the model or qwentts.cpp; the program reads such a sentence
  with the clip alone.
- **Loudness per model (item 275)**: `v0106c` measures every voice over its six sentences (BS.1770). The packs' `gains` (shared
  by 0.6B and 1.7B) were set to the mean of what both models need where they need about the same (within 1.2 dB); where they
  differ more (Spanish Male 2: 0.6B -24.2 LUFS, 1.7B -19.1 with the same gain), or the gain would pass 12 dB (Portuguese Male 3),
  the model's entry has `voiceGains` (`"<language>-<voice>": dB`, `readaloud::qwenVoiceGain`). Measured 2026-12-14 on qb-vm8
  (processor). Windows 0.106.0: GitHub's Windows machine measured some voices 2 to 3 dB louder, and not the same from run to run:
  1.7B Spanish Male 2 -19.0 in two runs and within range in the third, 1.7B Italian Male 2 -18.8, 0.6B Spanish Male 2 -18.0 (the
  third run). No fixed gain holds that within 2 LU; why Windows reads them louder is not known (a guess: other random numbers in
  the engine's sampling). `v0106c` allows 3 LU on Windows until a later phase decides how to even them out (a gain per sentence
  while reading was considered). The gains stay as measured on qb-vm8.
  `v0100s` checks that every own gain names a language and a voice of a Qwen3-TTS model and stays within -12 to 18 dB.
  `tools/models/make-catalog.py models-json` keeps `voiceGains` with the program's own words and gains when it writes the file
  anew (`models5` and `models6` compare its result with the committed file: run them after any change to `models.json`).

## 0.103.0: Qwen3-TTS on the processor (items 204 to 207, 215); AI Engine 1.2

- **Why it was slow**: `qt_synthesize` without `on_chunk` decodes the whole sentence at the end in windows of `codec_chunk_sec` (4 s) that
  each carry 144 frames on their left, and the reference clip's frames as well: about nine times the work, in one call that cannot be
  canceled. Measured on a processor (0.6B, 3 threads, 5 s of sound): 36 s; in pieces (`on_chunk`) and with the clip read once
  (`qt_extract_voice_ref`, the last four clips are kept): 8 s. So `engines/qbai` always streams, and `ai::Model::synthesize` always asks for
  pieces (an engine package of before 1.2 is fast that way too). `qwentts` uses half the logical cores; the program's number of
  cores does not reach it.
- **A reading and the speed test**: a worker that is told to stop is let go (`Session::letGo`) and ends when the engine lets it; the next one
  waits for it at most `kBusyMs` and then reads with another model, or says that this one is busy. `start()` ends a speed test.
- **The device**: `ai::Model::load()` loads again when another device is chosen. Speeds are kept under `readaloud/measured/` (the old
  `readaloud/rtf/` held figures of the slow engine).
- **The voices' order and loudness**: `voices` and `gains` (dB) of a model's and a pack's entry in `resources/ai/models.json`, measured
  2026-12-10: the pitch decides the order (1 the deepest), the gain brings each to -21 LUFS; `readaloud::audio::gain` keeps the peaks below
  full scale. A new voice needs both.

## Sticky Notes, a part of the program; the tool interface 1.5 (1.0, card S1, item 170)

- **The part**: `plugins/tools/sticky-notes` (`libqb-sticky-notes`), add-on folder `addons/sticky-notes` (manifest, `plugins.txt`),
  id `sticky-notes` in `packaging/builtin-addons.txt` and `addons::builtinIds()` (13 parts now). Android: a library inside the
  APK like the other writing tools (`CMakeLists.txt`'s list, `android-ci.sh`'s check). Made anew from the outside add-on
  Sticky Notes 1.2.1 (its author gave its function to the project; nothing of it is run, no name in the repository).
  `NoteModel.*` is the data (a note's JSON, the place in the text, the old add-on's `notes.ini`); `StickyNotes.*` the cards,
  the placing layer, the scope menu, the placement window and the list window.
- **Interface 1.5** (`src/tools/ToolApi.h`, `ui/ToolHost.*`, `ui/MainWindowTools.cpp`): `projectDataNames/projectData/
  setProjectData` (a tool's data in the project: `tooldata/<tool>/<name>.json`, written with `safesave::writeFile`, so the
  vault seals it and Live Sync's gate captures it; read with `vault::readFile`; ids of 40 characters at most, 256 KiB a file);
  `editorView()` (the editor area, the active pane's text editor and its one document, the visible text, the page, the
  pane); `addEditorButton()` (a tool command's button in every pane's header between back and forward,
  `EditorPane::addHeaderButton`, object name `headerTool:<key>`); the signals `editorChanged()` (the panes' signals, the
  text view's scroll bar, the active editor's `contentsChanged`, resize, show, hide and move of the area and the panes, the
  theme's notifier; joined into one queued signal by `Host::notifyEditorChanged`), `projectDataChanged(QString)` (Live
  Sync brought a tool's data: `MainWindowLiveSync.cpp`) and `projectClosing()` (before `closeProject` saves: a tool writes
  what waits); `Command::place` "insert" and "view" (`MainWindowBars.cpp`). No timer asks and no filter watches the program's
  events: the placing is a layer over the active editor (it takes the click, Esc and the loss of focus itself).
- **Where the notes are**: the notes of a document, of the project and of a place in the text are files of the project
  (one per note: two devices that change two notes never meet); the program's notes are one setting
  (`tools/sticky-notes/programNotes`, read again before each write: another window may have changed it). A project in
  Scrivener format keeps them in its working copy (`mergeFromOld` copies `tooldata/` with `objects/`); its backups hold
  the working copy. Copies, Save As, backups, restore and the encryption's conversion take every file of the folder, so
  they need no change.
- **A note at a place in the text**: a `QTextCursor` in the active editor's document follows the edits; at each
  `editorChanged` with the same document its place and the 24 characters around it are taken into the note, written
  1.5 s after the last change and when the document changes. The editors are made anew when a document is shown again:
  the place is found by `findAnchor` (the stored position while the text around it is still there, else the one place where
  that text stands); not found: the note waits at the top of its edge with a tool tip (property `lost`).
- **The old add-on** (id `private-sticky-notes`): `addons::replacedIds()`; its plug-ins are never loaded (`contentDirs`
  leaves its folder out), the Add-on Manager says why, nothing is deleted. Its notes are taken over once (setting
  `tools/sticky-notes/takenOver`): the program's at the part's start, the others when the project the add-on named by its
  file (`ProjectInfo::file`) is opened. The add-on's `notes.ini` is in `<data>/tools/private-sticky-notes/`.
- **A part's `minApp`** is at most the lowest of the three version lines (`APP_VERSION`, `APP_VERSION_WINDOWS`,
  `APP_VERSION_ANDROID`): the Windows program (0.100.0) refused the part while its manifest named Linux's 0.100.1 (Windows'
  checks `install-sticky-notes-windows`, `full-first-start`, `full-once`). The interface's number is checked exactly by
  `v061` and `v0990b`: raise them with it.
- **The editor a tool follows**: the text view's active editor is set without a signal when no editor has the focus (the
  emulated tablet); the program follows the shown document's editor at each `currentItemChanged` and `viewChanged`, and the
  part listens to its document's `contentsChanged` itself.
- **The suite** `sticky` compiles the part into itself and hands it to the program (`PluginManager::addToolForTests`), the
  same on Linux, Windows and the Android suites' app; `ls3` (the path class) and `lsx` (a note between two devices) check
  the Live Sync side.

## The full AppImage's start script (0.100.1, to-do 151)

- `build-full-appimage.sh` writes its own `AppRun`. It installs the program's parts (`--install-builtin-folder`) as the
  small AppImage's script does: only on a real start (not for `--version`, `--versions`, `--selftest`, `--help` or an install
  by hand) and with `QB_NO_UPDATES=1`, so that the AppImage's own program installs them also when a program update is
  active. Its own packages (`full-addons`) are installed at the first call of a version as before (v060 starts it with
  `--version` and expects exactly those). Before, the parts came with a `--version` call too, and v060's check failed on a
  machine whose build folder held the AppImage with the parts (the VMs after an AppImage build). v0100h checks the script.

## The review's fixes of the background model work (0.100.0 beta, STF4c)

- **Quit**: `ModelMemory::shutdown()` (start of `ToolHost::shutdownTools`, which the window's close calls before the tools shut down, and
  `aboutToQuit` in `main.cpp`) stops the idle timer and the low-memory monitor, raises `m_closeGeneration` (waits begun before end:
  `waitForUnloads` returns false, `requestLoadFromWorker` answers "The program is closing."), quits the unload thread and waits for it
  with `wait(10)` + `processEvents(ExcludeUserInputEvents)` for at most 5 s (Translation Helper's unloader calls `modelMessage`, a
  `BlockingQueuedConnection`); queued unloads that never began leave their models loaded. Undone by the next use (the thread starts
  again lazily, `startWatching` restarts the timer). `Engine::shutdown()` waits the same way for `prepare()`'s thread (`m_prepareThread`).
- **Pending loads count**: `pendingBytes(where, except)` (allowed, not yet `modelLoaded`) is taken off the available bytes and off a
  waiting load's `baseAvailable + freed`.
- **Used while queued**: `modelUsed` on an entry being unloaded puts the id into `m_keepIds` (under `m_unloadLock`); the job looks
  first and answers "stays" without calling the unloader; `unloadInBackground` and `unloadDone` clear it. Read Aloud's worker loads its
  model again once per sentence when `synthesize` fails with the model gone (and the sample rate is read again); Translation Helper's
  `RegisteredEngine` keeps the last model and threads per slot (`m_last`, cleared by a deliberate `unload(slot)`) and loads it again in
  `run`, `alternatives` and `variants` when the program freed it (`reloadIfFreed`, under `Busy`, so no later unload takes it).
- **Owners that end**: `modelmem::UnloadGuard<T>` {`QMutex lock`, `T *object`} in `ai::Model` and `OnnxRecognizer`; the destructor
  clears `object` under the lock first, the unloader calls `unloadIfIdle` only under the lock while it is set (so an end waits for an
  unload under way). Test switch `QB_AI_UNLOAD_MS` (in `Model::unloadIfIdle`), `QB_READ_ALOUD_START_MS` (Read Aloud's worker,
  between its look at the model and the first sentence).
- **Speech Transcription's close**: `~Engine` waits for its thread with `wait(10)` + `processEvents` (a job inside the registry is
  served; a wait for a free is ended by the shutdown above).

## Model frees and the engine's load off the window's thread (0.100.0 beta, STF4b)

- **Frees** (`core/ModelMemory.*`): `unloadInBackground(id)` runs the model's unloader in the registry's own thread
  (`unloadThread()`, a `QThread` with one worker object); the entry stays in the list, `unloading`, counted with its bytes, until
  `unloadDone` (posted back) removes it; a card's stored figure gets the freed bytes. `unloadFinished(id, freed)` is emitted then.
  A generation number per registration keeps a late result from removing a model registered anew under the same id.
- **Loads that need room**: `requestLoad(..., Unload::InBackground)` starts the unloads of the victims (the same order rules) and
  answers with `Decision::waitFor` instead of a decision; `requestLoadFromWorker` (static) asks through a `BlockingQueuedConnection`,
  waits in the calling work thread (`waitForUnloads`, a `QWaitCondition` on the ids being unloaded) and asks again; a victim that
  stayed (in use) is remembered for that load (`Request::refused`) and not asked again; a load that waited counts what its unloads
  freed (`max(now, available before + freed)`, as one step did). The result of an unload is posted to the registry's thread before the
  waiting thread wakes, so its next question sees it. Users: `ToolHost::requestModelLoad` from a tool's thread, `ai::Model::load`
  (Read Aloud) from its worker, the handwriting (`OnnxRecognizer::recognize`, asked in the window's thread: it asks again on
  `unloadFinished`, nothing waits). Asked in the window's thread, `requestLoad` still unloads there (`Unload::Here`, the tests).
- **Timer and signal**: `startWatching` uses `unloadIdleInBackground` and `onLowMemoryInBackground`; `unloadIdle()`/`onLowMemory()`
  stay synchronous for the tests. `unloadOne` skips a model that is already being unloaded.
- **Unloaders off the window's thread**: `ToolModels::unloadModel` is called in the registry's thread (`ToolApi.h` says so; the speech
  engine's `m_busy` is atomic; Translation Helper's `unloadAll` only takes its mutexes and calls the host, whose calls wait for the
  window's thread, which never waits for this one); `ai::Model::unloadIfIdle` and `OnnxRecognizer::unloadIfIdle` only try their locks.
- **The engine** (`core/AiEngine.*`): `Engine::prepare()` loads libqbai and reads its devices in a thread of its own (once;
  `prepared()` then, also after a failure; `packageChanged` allows another try while nothing is loaded); `knownDevices()` is the last
  list read, without a call into the engine (`devices()` stores it). Window-thread users: `ToolHost::aiDeviceChoices` (answers the one
  entry ("checking", "Checking ...") while it prepares; the speech options ask again every 200 ms, the list is disabled meanwhile and
  Apply keeps the stored choice), Read Aloud's `Controller::playPause` (`m_checking`: Play disabled with "Checking ...", it calls
  itself again on `prepared()`), `Controller::ready/start/fillMenu`, `ReadAloudPage::fill/showEngine/showSpeed/measure` (the page fills
  again on `prepared()`), `Session::start` (the known list when there is one). Test switch `QB_AI_ENGINE_LOAD_MS` (a slow load in
  `ensureLoaded`).
- Not changed: Kokoro's own library is looked up only by file (`kokoroEngineUsable`); `Session::start` and `measureSpeed` still call
  `ensureLoaded`, which returns at once once the window's Play or page prepared the engine.

## The window's thread at the start of a transcription, and the AI timing lines (0.100.0 beta, STF4)

- **Finding** (system test S-R02 on a worker machine, the real engine and the 874 MB model): the slow writer's typing gate, which starts right
  after Transcribe, had one pause of about 1.2 s; the fast writer after it had none. The cause is not known yet.
- **What runs in the window's thread** from Transcribe to the first text: `SpeechTool::transcribeRecording` (the model's place: settings and
  `stat` of the model file and its `.checked` marker; the engine object, made once; the empty `.txt.part`; `engineSettings()`; `Engine::start`,
  which only queues the jobs; the list of the panel, a listing of the transcription folder), then the registry's calls of the work thread
  (`modelMessage`, `requestModelLoad`, `reportDeviceMemory` per card, `modelLoaded`, `modelUsed` per piece: each a short function of
  `ModelMemory` run through `BlockingQueuedConnection`, the work thread waits, the window thread does not), the feed of the read recording
  through the `Segmenter` (at most 5 s of audio per timer tick, at most two pieces waiting) and each piece's text appended to the file.
  The work thread does the rest: the recording's reading (TRANSCRIPTION-6), `ai::Engine::ensureLoaded` (the `dlopen` of libqbai and, in
  `set_threads`, ggml's compute modules with Vulkan), `model_memory` (a `stat`), `aiPickDevice` (the device list read anew), the load.
  No step hashes or reads the model file in the window's thread; nothing in the window's thread waits for the work thread.
- **Moved**: `engineSettings()` read the model file's header (to know whether the model translates) in the window's thread: it is read by
  `Worker::prepare` now (`EngineSettings::modelTranslates` is set there). Test switch `QB_SPEECH_HEADER_MS` (`readModelHeader`).
- **Locks the window's thread could meet** while the work thread loads: `ai::Engine`'s mutex is held during the `dlopen` and the compute
  modules' setup, and libqbai's device list has a lock of its own; a window-thread call of `ensureLoaded`/`apiFor` or `Engine::devices`
  in that time waits. Callers in the window's thread: Options > Speech (`fillDevices`: `aiEngine`, `aiDeviceChoices`), Read Aloud's first
  Play (`Session::start`, `Controller::ready`) and its menu (`devices()`, once the engine is loaded). None of them runs while typing.
- **The registry's own work in the window's thread**: `ModelMemory::requestLoad` and the idle timer (every 30 s, `unloadIdle`) call the
  unloader of a model that has to go; the unloader frees the model (whisper.cpp, Qwen3-TTS, Translation Helper's engine) in the window's
  thread. With no model loaded the idle timer walks an empty list. That is the only model-registry work that can run during plain typing;
  no engine probe and no device list is read while typing.
- **Timing lines** (`QB_TIMING=1`, `core/Timing.h`: `timing::print`, `timing::threadName`): "speech transcribe start (window thread)" with
  its steps; "speech model load (work thread)" (model file, unload before, engine library, model memory, devices, registry message, registry
  request, load, registry loaded); "ai engine load (<thread>)" (package, library, compute modules) and "ai engine lock" when a thread waited
  for another's load; "ai devices ... read anew|as known, <thread>"; "registry <call> <n> ms: window thread <m>" (ToolHost: ", from a tool";
  `ai::Model` of Read Aloud without it): n is the calling thread's wait, m the window thread's share; "speech model ready",
  "speech run ... finished|cancelled|ended early". While a run is busy the engine's watch (a 25 ms timer of the window thread) prints
  "speech window thread late <ms>: <s> into the run, work thread: <step>" for every delay of 100 ms or more (`Holder::step`).
- Measured on the cloud machine (2 cores, no graphics card) with the real libqbai and whisper.cpp's small test model: engine load 101 ms in the
  work thread (library 38, compute modules 62), model load 66 ms, the window thread's longest pause during the slow writer 33 ms.

## espeak-ng as a ready-made dependency pack (0.100.0 beta)

- `tools/deps-pack.sh` has a seventh pack, `espeak` (recipe: the hash of `tools/get-espeak.sh` and the versions of gcc, make, autoconf, automake, libtool; fetch checks `version.txt`, `lib/libespeak-ng.a`, `include/espeak-ng/espeak_ng.h`, `data-min/phontab`). `tools/get-espeak.sh` asks for the pinned pack first (`QB_DEPS_PACK=0` builds from source) and keeps its stamp check; `deps.yml` builds it in the clean container (its `apt-get` line installs the tools). The recipe hash depends on the tools of the machine that prints it, so it is the workflow's hash that counts; until a line for it stands in `tools/deps-packs.txt`, the script builds from source as before.

## The official add-ons are parts of the program (0.100.0 beta, item 145)

- **The list**: `packaging/builtin-addons.txt` (12 ids; 13 since item 170, Sticky Notes), the same as `addons::builtinIds()` (suite v0100h compares them). The add-on
  folders in `addons/` stay (the packages are built from them); the parts are not release files. `tools/release-notes.py`,
  `tools/download-page.py` and `tools/full-addons-size.py` read the list. "Transcription Model" (package P7) is not in it on purpose;
  neither are `media-extra-formats` (only the full AppImage), `ai-engine` and `handwriting-engine` (they are not on the official list: no
  `official-addons/` entry; they stay optional, in the full AppImage as before, or the download of the settings pages) and the nine `dictionary-*`.
  The brief said 13; its list names 12 (Translation Helper counted, nothing else missing).
- **Where the packages travel**: AppImage: `usr/share/quillbinder/builtin-addons/*.qbpkg` (`packaging/linux/build-builtin-appimage.sh`, run by
  `release.yml` after the program update is built; it replaces the AppImage by the one with the parts and a new `AppRun` that runs
  `quillbinder --install-builtin-folder <dir>`, with the window of the full version, marker `builtin-addons-installed-<version>`). Program update:
  `builtin-addons/<id>.qbpkg` beside the program file, as payload files of the core package (`make-package.py core --builtin`, called by
  `build-update.sh`; the payload hashes in the signed manifest cover them). The full AppImage is made from the AppImage with the parts and adds
  `full-addons/` with the extra formats and the engines only. The AppImage's size is the sum of the parts: Speech Transcription (whisper.cpp),
  Media Playback (FFmpeg) and Translation Helper (CTranslate2) are the large ones; the update file grows by the same amount (the program refuses a
  package of more than 400 MB, `addons::inspect`).
- **The program** (`src/core/Addons.cpp`): `builtinFolders()` (the AppImage's folder, an update's folder, `QB_BUILTIN_ADDONS` for the checks),
  `installBuiltin()` (also called by `main.cpp` before the plug-ins load, so a program update and a start without `AppRun` install them
  too). Rules: once per version (marker); a part of the same id in the same version with the same files, or in a newer version, is left alone
  ("is there already"); an older one (a 0.99.0 add-on) is replaced; `finish()` does not switch the add-on on (`g_keepState`), so the state in
  `addons/state.json` ("disabled") and the add-on's settings (`QSettings` keys, data folders) survive. Packages from these folders count as signed
  by the program (`Unsigned::AllowAll`, as the full version's), since the file that carries them is signed. `removeAddon()` refuses a part.
  The parts keep their own version numbers and manifests; a part's signature (add-on key) is not checked at install time.
- **Add-on Manager** (`ui/AddonDialogs.*`): two lists, `addonList` (the others) and `addonParts` (the parts and the downloaded dictionaries); Remove is
  on for a dictionary and an ordinary add-on, off for a part. A part with plug-ins needs a restart after a tick, as before.
- **The dictionaries** (`core/Dictionaries.*`, `ui/DictionaryOffer.*`): table of the nine; the download is `AiDownloads::installEngine(id)` (the engine
  packages' code: address `<project>/releases/download/<tag>/dictionary-xx.qbpkg` from `ai::releaseTag()`, `QB_AI_ENGINE_SOURCE` for the checks,
  the project's signature required, no network object before the first Yes). Offered by File > Options > Corrections > Spelling (the list shows the
  nine as "not downloaded") and by the language choice under General. Not done: the first start with a system language that has a dictionary asks
  nothing (there is no window yet); the writer meets the question in Options. The sizes in the table are those of the packages of 0.100.0 (update
  them when `dictionary-*` change).
- **What the Windows and Android parts must do** (they build later): Windows: `packaging/windows/win-addons.sh` builds the same packages; `win-ci.sh` puts
  the parts of `packaging/builtin-addons.txt` (the `windows-x64` ones for the add-ons with libraries) into `builtin-addons\` beside the program in the
  zip and the setup, and into the update the way `make-package.py core --builtin` does (the Windows update is a bundle today: put them in its core
  package instead, or keep the bundle and drop the "already there" skip); `builtinFolders()` already looks at `<appDir>/builtin-addons` and, for an
  update, beside the program file; the full zip keeps only the extra formats and the engines; the nine dictionaries stay out (the engine packages' address
  has no `-windows` suffix for `dictionary-*`). Android: the APK carries the parts in `assets:/builtin-addons` and `MobileStart.cpp` must call
  `installBuiltin` on a copy of that folder before the plug-ins load (as `installFullAddons` does for the translator); the dictionaries are
  `dictionary-xx-android.qbpkg` (`engineAsset` adds the suffix), and Android's own hunspell packs stay what they are.

## The license: GPL-3.0-or-later (0.100.0 beta)

- Own source: `LICENSE` (the GPL 3 text, unchanged from Ubuntu's `common-licenses/GPL-3`), `NOTICE`, SPDX `GPL-3.0-or-later` in
  the AppStream file. "Or later" because nothing in the tree said "only". Third-party files keep their own headers.
- The first entry of Help > Third-Party Licenses is `quillbinder-GPL-3.0.txt` (LICENSE then NOTICE) in `resources/licenses`,
  `resources/licenses-windows` and `resources/licenses-android`; `tools/licenses-extra.json` and
  `packaging/windows/collect-licenses-windows.py` name it. Keep the three copies equal to LICENSE and NOTICE when either changes.
- Texts: About (three variants in `MainWindow::aboutText`), `LicensesDialog`, `tools/release-notes.py`, the manual's "Credits and license"
  and the Quick Start Guide in all languages. Checks: `v040` (LICENSE, NOTICE, THIRD-PARTY.md, About, first license entry), `v050`, `v060`.
- The official add-ons' licenses are listed in the report of the work package; only the Translation Helper's source is a project of its own.

## 0.99.0: Live Sync transport, identity, pairing, the wallet (work package 1)

- **Botan modules**: `tools/get-crypto.sh` and `packaging/windows/win-crypto.sh` add `x509 tls13 argon2` to `BOTAN_MODULES`; the list is part of the
  Linux `STAMP` (before, a finished `build/crypto` was never rebuilt for a changed list; the Windows stamp already holds the script's hash). The pack key
  of `tools/deps-pack.sh` is the script's hash, so `deps.yml` builds the packs anew. `CMakeLists.txt` finds `botan/tls.h` and `botan/argon2.h` in the pack
  and defines `QB_HAVE_BOTAN_TLS` for `qbcore`; an older pack builds everything as "not available" (the suite then skips what needs TLS).
- **C++20 for four files**: Botan 3 headers need C++20, the program is C++17. `Wallet.cpp`, `DeviceIdentity.cpp`, `TlsLink.cpp` and `Pairing.cpp` get
  `-std=c++20` through `set_source_files_properties`; no public header of the program includes a Botan header (pimpl), so everything else stays C++17.
- **Ed25519 probe (2026-11-28, Botan 3.14.1)**: TLS 1.3 with Ed25519 certificates and client authentication fails ("Failed to agree on a signature
  algorithm"): `Signature_Scheme::all_available_schemes()` has the EdDSA schemes commented out for certificates. The same exchange with ECDSA P-256
  certificates works (both sides active, data passes). So the device key is **ECDSA P-256**; signatures for proofs, votes and membership records are
  ECDSA with SHA-256 (`DeviceIdentity::sign/verify`, fixed r||s form). A later Botan that supports EdDSA certificates would be a new key kind and a new pairing.
- **Trust**: `TlsLink` verifies in `tls_verify_cert_chain`: one self-signed ECDSA certificate, then `TrustPolicy::decide(pin, isServer)`. A client refuses
  a server it does not know (`IDENTITY_MISMATCH`, the handshake is stopped); a server completes the handshake with an unknown key and says only
  `{"t":"ERROR","code":"NOT_PAIRED"}` before closing, so that nothing (no names, no counts) leaves. Policy: TLS 1.3 only, AES-GCM, ECDSA with SHA-256/384,
  X25519 and P-256, client certificate required, no tickets (`Session_Manager_Noop`).
- **Pairing**: the nonces and the commitment are in `Pairing.h`. A man in the middle who only relays frames is stopped by the guest's commitment check
  (the host committed to the pins it saw); one who plays both roles with keys of his own gets different codes on the two devices. After a pairing the side
  that finishes last closes the link; `MemLink::close` delivers what was sent before the close first, as a wire does (a closed link must not overtake a
  confirmation).
- **The wallet** (`src/core/crypto/Wallet.*`, used by `KeyStore::system()` as `FallbackStore`): file `<data>/wallet.qbw`, header line with the Argon2id
  costs (limits `kMaxMemoryKiB`, `kMaxPasses`, `kMaxLanes` guard against a planted file) and the salt and nonce, AES-256/GCM over the entries with the
  magic and header as associated data. Each write seals the whole file again under a fresh nonce and replaces the file (`QSaveFile`). The unlock handler
  (`Wallet::setUnlockHandler`) is set by the window code; **no code sets it yet** (the dialog comes with Live Sync's pages), so today `KeyStore::system()`
  behaves as before where the system has no key store. Test switches: `QB_TEST_KEYSTORE=file:<path>` (a plain JSON store shared by processes),
  `QB_TEST_WALLET_FAST=1` (a cheap Argon2 setting), `QB_TEST_WALLET_PASSPHRASE=<text>` (answers the question).

## 0.99.0: the label is one setting per system

- `CMakeLists.txt` holds `APP_VERSION_LABEL` (Linux's, in the first column: every Linux script, `release.yml`,
  `tools/publish-release.sh`, `tools/release-notes.py` and the shared tools read this line), `APP_VERSION_LABEL_WINDOWS`
  and `APP_VERSION_LABEL_ANDROID`. A Windows or an Android build takes its own as `APP_VERSION_LABEL` (a second
  `if(WIN32)` / `elseif(ANDROID ...)` block after the version one), so that `AppInfo.h`, `APP_VERSION_SHOWN` and the
  program see one label. `tools/update-feed.py` takes the label of `--system` (`--label` still wins).
- A normal release has an empty label and gets plain names: tag `v1.0.0`, `Quillbinder-1.0.0-x86_64.AppImage`,
  `Quillbinder-1.0.0-Linux.AppImage`, `quillbinder-1.0.0-update.qbpkg` (the names with a label are made with
  `${LABEL:+-$LABEL}`; never write `-$LABEL` alone; the files of a release have none since 0.116.0: `repository.md`). The download page's note leaves out "This is a ... version" without a
  label. `verlines` runs this as a dry run (a copy with 1.0.0 and empty labels).
- Still hard-coded for Windows and Android (their parts follow later): the tags `v<version>-windows-experimental` /
  `-android-experimental` in `release-windows.yml` and `release-android.yml`, and the file names in `packaging/windows/`
  and `packaging/android/`.
- A security version is found by number only: the update check offers "recommended (security)" when a listed version lies
  after the installed one and not after the newest (`securityBetween`, `src/core/UpdateCheck.cpp`), so a program on 0.95.0
  sees 0.99.0's mark even when 1.0.0 is the newest, as long as 0.99.0 stays in `packaging/update-feed/security.json` (the
  feed also keeps what the previous feed listed).
## 0.99.0: tool interface 1.3, the rule for the AI models' memory

- **Interface** (`src/tools/ToolApi.h`; `apiVersion() == 130`): new functions at the end of `ToolHost` (`aiThreads`, `modelMessage`,
  `keepRunning`, `lowerThreadPriority`, `requestModelLoad`, `modelLoaded`, `modelUsed`, `modelUnloaded`, `reportDeviceMemory`)
  and a third interface `ToolModels` (IID `org.quillbinder.ToolModels/1.3`, `bool unloadModel(id)`), declared with
  `Q_INTERFACES(qb::tools::ToolInterface qb::tools::ToolModels)` and found by `ToolHost::models()` like the 1.1 part. A tool calls
  the new functions only when `apiVersion() >= 130`. `tests/tool12/` holds a tool built with the header of 1.2 (it still loads
  and runs), `tests/tool13/` a tool of 1.3. The add-on project `addons/translation-proofreading/source/third_party/quillbinder/ToolApi.h`
  is a copy of 1.2 and stays so until that add-on adopts 1.3.
- **The model's id** is `<tool id>:<name>`; the part before the colon tells the program whom to ask to unload it. Calls
  from a worker thread are passed to the main thread (blocking), so a tool may call from where it loads; do not call while the
  main thread waits for that thread.
- **`src/core/ModelMemory.{h,cpp}`** keeps the list (`requestLoad`, `modelLoaded`, `modelUsed`, `modelUnloaded`) and applies the rule
  (a memory `where` is `"ram"` or `"gpu:<name>"`; RAM from `SystemMemory`, a card from the engine's report; unknown figures
  never refuse). Order of `requestLoad`: above 50 % used, the models of that memory unused longest go one by one until it is at
  or under 50 %; then, if the new model would bring it over 80 %, further models go (longest unused first) only when that
  can make it fit, else nothing more is unloaded and the load is refused (the 50 % step has run already: [helper's choice]).
  A model whose owner answers `false` (in use) is skipped. Freed bytes are counted from the model's registered size, because
  the system's figures lag behind an unload.
- **Idle**: a timer every 30 s unloads models unused for the set time. **Low memory** (`LowMemoryMonitor`): models used within the
  last 30 s are not idle for it. The count of changes under way (`changeBegin`/`changeEnd`) drives the standing text of the
  message line (`MessageLine::setStatus`) under the inspector (`Inspector::messageLine`; `MainWindow::modelLine()` takes the binder's line while the inspector is hidden); a load that is allowed counts as under way until `modelLoaded` (or `modelUnloaded`
  when it failed).
- **`SystemMemory.h`**: `SystemMemoryLinux.cpp` (`/proc/meminfo`; PSI trigger `some 150000 2000000`, a window that is a multiple of
  2 s as an unprivileged trigger needs, watched by a `QSocketNotifier` of type Exception), `SystemMemoryWin.cpp` and
  `SystemMemoryAndroid.cpp` (compile only on their systems; not built or run in the Linux part). `KeepAlive.h` keeps the reasons;
  `KeepAliveNone.cpp` (Linux, Windows) does nothing, `KeepAliveAndroid.cpp` is a stub for the Android part. CMake picks the
  files per system (`CORE_SOURCES` filter).
- **Settings**: `app/aiThreads` (0 = the default, so it follows the computer) and `app/aiUnloadMinutes` (10); program-only
  (`settingslayer::programOnly`), not in profiles; handed over in `AppSettings::pushToModules`.
- Suite `v0990b`.
## 0.99.0: the encryption block of CMakeLists.txt on three systems, and the packs in the Linux workflows

- The RNP block no longer excludes Windows and Android: it takes the libraries from `QB_CRYPTO_DIR` (Linux and Android
  `lib<name>.a`; Windows MSVC `.lib` files, with or without the `lib` prefix, found by name). Windows adds `RNP_STATIC` (the
  headers say dllimport without it), vcpkg's zlib (`ZLIB::ZLIB`) and `bcrypt advapi32 crypt32 user32 ws2_32`; Android
  links the NDK's zlib with `-lz`, one prefix per ABI. Not tried on Windows or Android here (no such build in this tree).
  The Linux link lines of the program and of `qb_v0990e_tests` and the program's `ldd` are byte for byte the same as before.
- `release.yml` (job `build`: the cache under `deps-linux-crypto-<hash>` then `tools/get-crypto.sh`, written to the cache on
  main; job `tests`: the three caches read only, then the three scripts), `ccache.yml` and `system-test.yml` fetch the
  crypto, AI engine and ONNX Runtime packs before they configure; suite `deps` checks it.

## 0.99.0: the packs crypto, onnxruntime and aiengine (Linux)

## 0.99.0: the AI engine packages

- **Two packages, add-ons of their own** (decision 3): `addons/ai-engine` (ggml 1.x with its CPU modules and, from the
  GitHub pack, the Vulkan module; whisper.cpp, libqwentts (Qwen3-TTS), libsonic and our
  libqbai; since 0.100.0 without libllama and libmtmd: Pocket TTS is gone, interface version 3 adds the temperature and `stretch_pitch`) and `addons/handwriting-engine` (ONNX Runtime's `libonnxruntime.so.1`, no wrapper: Handwriting opens it itself and
  calls `OrtGetApiBase`; `ai::onnxRuntimeLibrary()` finds it). Payload `engine/lib` (every library with RUNPATH `$ORIGIN`, the
  compute modules beside them) and `engine/licenses` (the libraries' own license files from the pack, the texts of the code
  libmtmd and the CPU modules hold besides their own (stb_image, miniaudio, subprocess.h, xxHash, SHA-1/SHA-256, llamafile's
  sgemm; taken from the pinned sources into `addons/ai-engine/payload/engine/licenses`), and a `README.txt` written by
  `stage.sh` that names every library). `minApp` 0.99.0; `make-package.py` adds the runtime as for every add-on with libraries;
  signed with the add-on key at release like the other add-ons. `stage.sh` exits 3 (left out) without the pack or without
  libqbai; the file `may-be-missing` in their folders lets `build-full-appimage.sh` leave a package out that was not built
  (with a message) instead of failing, so a release without the packs still builds. `tools/check-engine-package.py` checks a
  finished package (the expected libraries, nothing else, README names each, the license files, `ldd` of each needs only the
  package and glibc's libraries, libstdc++ and libgcc_s, `libvulkan.so.1` only for `libggml-vulkan.so`, RUNPATH `$ORIGIN`).
  Sizes from the published packs: "ai-engine" 21.4 MB with the Vulkan module (10.5 MB without), "handwriting-engine"
  13.1 MB. ONNX Runtime comes from Maven Central (the JAR's `linux-x64` library, `tools/get-onnxruntime.sh`), whose package
  holds Microsoft's `ThirdPartyNotices` and `Privacy.md` but not ONNX Runtime's own MIT text: that text is in the recipe
  (`addons/handwriting-engine/payload/engine/licenses/LICENSE-onnxruntime.txt`); `stage.sh` adds the pack's license files and
  its `README.txt` (the Maven coordinates and SHA-256) as `SOURCE-onnxruntime.txt`. Seen in the session with the published
  Vulkan pack: the Vulkan module loads from the package's folder with the system's `libvulkan.so.1`, and Mesa's software
  renderer (lavapipe) is not listed as a device by ggml, so Automatic never takes it.
- **libqbai** (`engines/qbai/qbai.cpp`, built by `engines/qbai/CMakeLists.txt` only when the pack is there at configure time
  (`QB_AI_ENGINE_DIR` or `build/ai-engine`), into `<build>/qbai/libqbai.so.1` with links to the pack's libraries beside it,
  as in the package; not `<build>/ai-engine`, which is the pack's own default folder). The program links none of it.
- **The C interface** `src/tools/QbAi.h` (the program and add-ons include it): one exported entry `qbai_get_api(int version)`
  returning `const struct qbai_api *`, a table of function pointers, `QBAI_API_VERSION` 2 since Speech Transcription 1.10 (1 before). A newer library keeps every function
  of an older version at its place and adds new ones at the end; `qbai_get_api(v)` answers for every `1 <= v <=` its own
  version (NULL above), and `size` says how much of the table there is. Every parameter struct begins with its own `size`.
  Functions: `engine_version`, `last_error` (thread-local, English), `device_count(refresh)`/`device_get` (index 0 the CPU, then
  ggml's GPU and IGPU devices in ggml's order with `ggml_backend_dev_memory`, for Vulkan the driver's budget),
  `set_threads`/`threads`, `model_memory` (an estimate from the files: whisper file + 25 % + 200 MB, Pocket TTS + 20 % + 256 MB,
  Qwen + 25 % + 1 GB; the catalog's `memoryMB` wins), `load`/`unload`/`model_info`/`voice_name`/`language_name`, `transcribe`
  (16 kHz mono float; segment, progress and cancel callbacks on the calling thread), `synthesize` (one sentence; `chunk`
  streams it, `cancel` stops it; both may run on an engine thread: qwentts.cpp computes on a worker of its own), `free_text`,
  `free_pcm`, `stretch` and `stretch_begin/feed/end` (Sonic, speed 0.5 to 4, pitch kept). Threads: one model per handle,
  calls on a handle from one thread; load, transcribe and synthesize from a worker that lowered its priority first (ggml's
  and qwentts.cpp's threads are started from it and inherit the nice value).
- **How the models are driven**: whisper.cpp with `use_gpu`/`gpu_device` (its device number counts ggml's GPU and IGPU devices,
  so it is our index minus 1). Pocket TTS: `llama_model_load_from_file` with `devices = {card}` (an empty list for the CPU,
  `n_gpu_layers` 0), a context with `embeddings = true` and `n_ctx` 4096, `mtmd_init_from_file` for the mmproj, then
  `mtmd_helper_gen_audio_*` as llama.cpp's own `tools/tts/tts.cpp` drives it (prompt steps, then one frame per `step_gen` from
  the hidden state; the sampled token is not used by Pocket TTS but the loop takes one: a plain `llama_sampler` chain, since
  libcommon is not in the pack); the voice is `mtmd_gen_audio_get_voice(name)` or a clip through `mtmd_bitmap_init_from_audio`
  when the model has its voice encoder. Qwen3-TTS: `qt_init` with `device` = ggml's name ("Vulkan0", "CPU"), `max_batch` 1,
  `codec_chunk_sec` 4 (bounds the decoder's memory), language codes mapped to qwentts.cpp's names ("en" -> "english", else
  "auto"), Base with a reference clip (resampled to 24 kHz, linearly) and its text, CustomVoice with a speaker and an
  instruction; VoiceDesign is not offered. **Limit**: qwentts.cpp takes half the logical cores itself (no switch in its API),
  so the shared setting of the cores does not reach Qwen3-TTS.
- **The program's side** `src/core/AiEngine.{h,cpp}`: `Engine` (one per process, kept to the end) finds the installed
  "ai-engine" (`addons::installedAddons`, switched on, of this runtime) and its `engine/lib/libqbai.so.1`, opens it with
  `QLibrary` on first use (`ensureLoaded`, from any thread), checks the version and `size`, hands the shared setting of the
  cores over, lists the devices (and reports the cards to `ModelMemory`). A package installed while one is loaded takes effect
  at the next start (`restartNeeded`; the libraries are in use). **Pitfall**: before loading it looks with `dl_iterate_phdr`
  for libraries of the engine's names (`libwhisper.so.1`, `libggml.so.1` ...) already loaded from another folder (Speech
  Transcription up to 1.9 brings its own whisper.cpp): the system's loader goes by the name and would give libqbai that copy,
  so the engine is refused with a message (restart, or update that add-on). The other way round (the engine loaded first,
  then Speech Transcription 1.9) is that add-on's matter; 1.10 uses the engine. `pickDevice` is the one rule of the device
  choice: "auto" takes the card whose free memory holds the model (a card with memory of its own before a graphics part that
  shares the RAM, then the one with more free memory; size unknown: the CPU), "gpu:<name>" that card while it is there,
  "cpu". `Model` (one per function and model, id "<function>:<model>") asks `ModelMemory::requestLoad` before every load (from
  a worker the call waits for the main thread), loads, then `modelLoaded`; when Automatic's card is refused by the 80 % rule,
  or the card fails to load it, it tries the CPU once; its unloader answers false while a job runs (an atomic count and a
  `tryLock`), so `ModelMemory` never waits. Device names: "gpu:<the card's name>", " #<index>" added for a second card of
  the same name.
- **Tool interface 1.3** (no new version number: 1.3 was not published before these functions): `ToolHost::aiEngine(version)`
  returns the program's own table (`const qbai_api *`; ToolApi.h forward-declares the struct), so an add-on never opens
  libqbai itself; `aiPickDevice(choice, bytes, &where)` applies the rule and gives the index and ModelMemory's `where`;
  `aiDeviceChoices()`; `aiPanel(kinds, parent)` the program's install panel; `aiModelFile(id, role)`.
- **The catalog** (`src/core/AiCatalog.{h,cpp}`, `resources/ai/models.json`, built into the program; format 1, the pattern of
  models-4's `catalog.json`): `{"format": 1, "release": "models-5", "models": [{id, title, summary, kinds ["tts" | "asr" |
  "handwriting"], engine ("whisper" | "pocket-tts" | "qwen3-tts" | "onnx"), languages (ISO codes, "*" for many), voices,
  license, licenseUrl, credit, source, nonCommercial, sizeMB, memoryMB, release, model, extra, files [{name, asset, size,
  sha256, parts [{asset, size, sha256}]}]}]}`. An id or file name that would leave its folder is left out; a file without its
  SHA-256 is "not published yet". The models go into `<data>/ai-models/<id>` (`qb::dataDir()`), `.checked` marks a model whose
  files were all checked, `.<name>.ok` a file checked in a download that stopped later (it is not fetched again). Until the
  `models-5` workflow writes it, the catalog lists no models.
- **Downloads** (`src/ui/AiDownloads.{h,cpp}`, Qt Network is in qbui, not qbcore): only by a button (no network object before);
  the addresses are `<APP_HOMEPAGE>/releases/download/<release>/<asset>` for models and
  `.../releases/download/v<version>[-<label>]/ai-engine.qbpkg` (Windows `ai-engine-windows.qbpkg`, Android
  `ai-engine-android.qbpkg`: names of a later part) for the engine, never asked from a server; the request carries the
  program's name only, as the check for updates. Each piece is checked against its size and SHA-256 while it comes in, a file
  in parts again as a whole. An engine download must be signed by the project (`Unsigned::Refuse`); a file the writer chose
  may be unsigned after the warning (`AllowAddons`). Test builds accept unsigned packages unless `QB_REQUIRE_SIGNED` is set
  (the installer's own rule). Test switches: `QB_AI_ENGINE_LIB` (a libqbai to load instead), `QB_AI_CATALOG`,
  `QB_AI_MODEL_SOURCE`, `QB_AI_ENGINE_SOURCE` (a folder or an address ending in "/").
- **The panel** (`src/ui/AiInstallPanel.{h,cpp}`): the engine's state with Install the Engine / Install Again and Install from
  File..., the catalog's models of the given kinds (languages, download, memory, license, state), a detail line (summary,
  credit, license link, why a model cannot be downloaded), Download / Delete, a progress bar with Cancel. The pages of Read
  Aloud and Handwriting place it; Speech Transcription gets it through `aiPanel`.
- Suite `v0990h` (a fake libqbai in `tests/fakeqbai`); the release workflow builds the two packs from source into its cache
  (D3) and checks the packages with `tools/check-engine-package.py`.




Three more dependency packs (`tools/deps-pack.sh`, `.github/workflows/deps.yml`, the pattern of the 0.93.0 packs); each recipe
is its `get-*.sh` script (a hash over it and the build machine), each part pinned by tag **and commit** (the script stops when
a tag points elsewhere), none changed except where said here.

- **crypto** (`tools/get-crypto.sh`, prefix `build/crypto`): Botan 3.14.1 (minimized, static, `-fPIC`), json-c 0.19, bzip2
  1.0.8 (the libarchive project's GitHub mirror of it, tag `bzip2-1.0.8`), zlib 1.4, RNP v0.18.1 with its submodule sexpp
  (fetched by its commit), all static, with the license texts in `licenses/`. `tools/check-crypto.sh` builds
  `tests/crypto_pack_check.cpp` against it (a key made in memory, a buffer encrypted with bzip2 compression and decrypted
  again) and links the libraries into a shared object too; `ldd` shows only libstdc++, libm, libgcc_s and libc. Pitfalls found:
  RNP's module list (`ci/botan3-modules`) names `curve25519`, which Botan 3.14 made internal: the public module is `x25519`;
  RNP asks for the `pcurves_*` modules of the curves since Botan 3.7 (here the six NIST/secp ones, Brainpool and SM2);
  RNP 0.18.1's `crypto/mem.cpp` uses `strlen` without `<cstring>` (the build adds `-include cstring`, the source stays as it
  was tagged); RNP has **no switch for bzip2** (`find_package(BZip2 REQUIRED)`), so bzip2 stays; Ubuntu's `libz.a` is **not**
  position-independent (it cannot go into a shared object, only into a PIE program), so zlib is built in the pack;
  RNP 0.18.0 is withdrawn and 0.18.2 was not tagged on 2026-11-27, so 0.18.1.
- **CTranslate2 4.9.1** (translator recipe, Linux only, the user's decision; fixes #2159, validation of token ids that disable logits);
  Windows and Android recipes stay at 4.9.0. sentencepiece stays at 0.2.1: 0.2.2 and 0.2.3 need abseil-cpp built separately.
- **onnxruntime** (`tools/get-onnxruntime.sh`, prefix `build/onnxruntime`): taken from **Maven Central**, not from GitHub: the
  repository microsoft/onnxruntime is not public under that name any more (its release list answers 404, `git ls-remote` asks for a
  login; PyPI and Maven Central have 1.32.0). The Linux library is `ai/onnxruntime/native/linux-x64/libonnxruntime.so` of the JAR
  `com.microsoft.onnxruntime:onnxruntime:<v>` (the same JAR has `win-x64/onnxruntime.dll` for the Windows part); the C headers are
  `headers/*` of the AAR `com.microsoft.onnxruntime:onnxruntime-android:<v>` (its `jni/<abi>/libonnxruntime.so` are for Android
  later). Pack: `include/`, `lib/libonnxruntime.so.<v>` with the symlinks `libonnxruntime.so.1` and `libonnxruntime.so` (the program
  `dlopen`s the full path of `libonnxruntime.so`, then `OrtGetApiBase`), `licenses/`, `README.txt` (coordinates, version, SHA-256).
  The SHA-256 of both files is **not pinned yet**: while `SHA256_JAR` or `SHA256_AAR` is empty the download is accepted only with
  `QB_ONNXRUNTIME_FIRST_RUN=1` (set by deps.yml). That run reads `maven-metadata.xml` of both packages, takes the newest plain release
  both have (a version with a word in it is a pre-release), prints both versions, the file lists of both files (native libraries,
  headers, licenses), the `NEEDED` list of the library (`objdump -p`; it must name only base-system libraries) and
  `pin this: VERSION=... SHA256_JAR=... SHA256_AAR=...`, which the lead puts into the script (the recipe's hash changes, the pack is
  made again in seconds). License files that the JAR or AAR carry go into `licenses/`; where they carry none the MIT text named by the
  POM's license entry is written there and the README says so. `QB_MAVEN_URL` changes the repository (tests: a `file://` folder).
  The program never links the library. The security watch reads this part from Maven Central (`"maven"` in `tools/security-watch.json`:
  `maven-metadata.xml` for newer releases, OSV for the Maven package and version; no GitHub advisories).
- **onnxruntime** (`tools/get-onnxruntime.sh`, prefix `build/onnxruntime`): Microsoft's prebuilt `onnxruntime-linux-x64-1.32.0.tgz`.
  The session that made the script could not download it (the repository of microsoft/onnxruntime is closed to it; the release
  page answers 403/404), so a pack is needed: the workflow downloads it. The SHA-256 is **not pinned yet**: while `SHA256` in the
  script is empty the download is accepted only with `QB_ONNXRUNTIME_FIRST_RUN=1` (set by deps.yml), and the script prints
  `pin this: SHA256="..."`, which the lead puts into the script (the recipe's hash changes, the pack is made again in seconds).
  The program never links the library (`dlopen` + `OrtGetApiBase`).
- **aiengine** (`tools/get-ai-engine.sh`, prefix `build/ai-engine`, `tools/ai-engine/qwentts/CMakeLists.txt`): ggml 1.1.1,
  whisper.cpp 1.9.6, llama.cpp b12808 (libllama and libmtmd), qwentts.cpp and Sonic at pinned commits, on **one** ggml (installed
  first, the others use it as a system library), shared libraries with `RPATH=$ORIGIN`, ggml with `GGML_BACKEND_DL`,
  `GGML_CPU_ALL_VARIANTS` and the Vulkan module as its own library. The only change to a source: `ggml.h` gets
  `GGML_MAX_NAME 128` instead of 64 (qwentts.cpp's audio tokenizer has longer tensor names; the size is part of the layout of a
  tensor, so the installed header carries it and every consumer must include that header, not another copy).
  qwentts.cpp's own CMake file is not used (it builds a fork of ggml as a submodule, a server and tools): the wrapper builds
  its three source files as `libqwentts.so`; its ggml fork differs from ggml 1.0.0 by one CPU speed-up (a fused snake activation)
  and one Metal kernel, nothing the source calls by name.
  Proven in the session (no Vulkan: its shaders need a runner with more memory): whisper.cpp 1.9.6 vendors ggml 1.0.0 but
  builds and runs on the pack's ggml 1.1.1 (`WHISPER_USE_SYSTEM_GGML`); llama.cpp b12808 vendors the very same ggml commit as the
  1.1.1 tag; a test program linked against libllama, libwhisper, libqwentts and libsonic loaded the CPU module and created a
  Sonic stream; every library has `RUNPATH=$ORIGIN` and needs only libstdc++, libm, libgcc_s, libc and its siblings. ggml's
  installation puts the compute modules into `bin/`; the script moves them next to the libraries. The Vulkan module configures
  with Ubuntu 24.04's packages and all its 349 steps built (one session run was killed for memory: `mul_mm.comp.cpp.o` is a
  huge generated file, build it with `-j1` or on a bigger machine), a 34 MB library that needs `libvulkan.so.1` only when loaded.
  llama.cpp b12808 runs **Pocket TTS** (architecture `pockettts`: the text side in libllama, the flow net inside the mmproj in
  libmtmd, which is why libmtmd is built with `LLAMA_BUILD_MTMD=ON`) and also has a Qwen3-TTS path of its own (libmtmd's
  `qwen3tts-gen`), apart from qwentts.cpp. whisper.cpp 1.9.6 also installs `libparakeet`.

## 0.100.0: the style clips of the designed voices (`models-6.yml`, release `models-6`)

- **What**: the 0.99.0 voices had three styles. The new clips are a grid: **5 emotion steps** (1 whiny, 3 neutral, 5 happy) x **5 expression
  steps** (1 calm, 3 even, 5 active) = 25 clips per voice, 6 voices, 7 languages (same voices, languages and reference texts as `design-voices.py`,
  which `style-clips.py` imports). The wording of each step is English (`EMOTIONS`, `EXPRESSIONS` in `style-clips.py`); a clip's instruction is
  "voice description, emotion step, expression step". The old styles are points of the grid: **calm 3/1, neutral 3/3, action 3/5** (in
  `styles.json` as `presets`). `design-voices.py/.cpp` and `models-5.yml` are unchanged (`models-5` is never touched).
- **Tools**: `tools/models/style-clips.cpp` (built in the job next to the engine pack's libraries, public `qwen.h` only) has two modes: `synth`
  (VoiceDesign model; one line per clip: name, seed, instruction, text) and `embed` (**Base** model: `qt_extract_voice_ref` needs the speaker
  encoder, which the VoiceDesign model has not; it prints `ref_spk_emb` of each WAV). `style-clips.py` runs them and whisper.cpp's command line.
- **A job = one voice in one language** (`clips`, matrix 7 x 6 = 42, `max-parallel: 20`): the **middle clip (3/3) first**, up to three tries
  until it passes the basic check and the understanding check; its embedding is the voice's reference. Then the 24 others, a round per seed
  (only clips that did not pass yet are made again). Checks: **basic** (the 0.99.0 check: 5 to 25 s, RMS above 0.01, no clipping run),
  **speaker** (cosine with the reference at least `SPEAKER_MIN` 0.70), **understood** (whisper.cpp `ggml-large-v3-turbo-q8_0.bin`, word error
  rate against the reference text, case and punctuation ignored, at most `WER_MAX` 0.20). The first try with all three checks is used; when all
  three tries fail, the **best try** (most checks passed, then the highest cosine, then the lowest word error rate). A failed clip never fails the
  job; only a clip that no try made at all (`missing`) does, after the logs are written. **Both thresholds are guesses made before the first run
  (nothing was measured)**: every value of every try is in `clips-<lang>-<voice>.tsv` (chosen try, `mode` pass or best-try) and
  `tries-<lang>-<voice>.tsv`; the summary shows the spread (min, 10 %, median, 90 %, max) and the weakest clips per voice: tune from it.
- **whisper.cpp**: the pack of `tools/get-whisper.sh` has no command line, so the job builds `whisper-cli` at the pin of that script (v1.9.5,
  commit d1be6fd), static, AVX2, CPU only, cached by `actions/cache` (key with the commit). The model (874,188,075 bytes, SHA-256
  317eb69c...259a1; group `whisper-large-v3-turbo-q8` of `models-6-sources.json`, at a Hugging Face commit) is cached too; `fetch-hf.py` checks
  size and SHA-256 every time. `whisper-cli` resamples the 24 kHz clips itself.
- **Jobs**: `state` (does `models-6` have `catalog.json`: then nothing runs) -> `clips` -> `collect` (read-only: one `read-aloud-styles-<lang>.zip`
  with 150 clips and `styles.json`, merged `clips-<lang>.tsv` / `tries-<lang>.tsv`, `catalog.json` by `make-catalog.py styles`, `weakest.md`) ->
  `publish` (the only job with `contents: write`, no checkout; creates the pre-release "not for downloading", uploads without `--clobber`,
  catalog last, prints the weakest clips into the job summary). A push to a branch `models-6/**` runs it too. A place for a further part
  (kokoro) is marked in the workflow; nothing of it exists.
- **The program's catalog**: `models-6.json` defines the seven entries `styles-<lang>` (kind `stylepack`, own `release` models-6, so that no
  model list shows them); they are in `resources/ai/models.json` with size 0 and no SHA-256 (= "not published yet"). After a run:
  `python3 tools/models/make-catalog.py styles-json resources/ai/models.json --catalog catalog.json` (the catalog.json of `models-6`); the mode
  `models-json` keeps the style entries that are in the file.
- **Time** (estimate: the 0.99.0 run needed about 14 minutes for 18 clips on a runner, about 46 s per clip, plus 6 minutes for the engine):
  25 clips with about 1.3 tries each is 35 to 40 minutes of designing, whisper about 10 to 15 minutes, the embedding a few minutes, the
  downloads and the build 10 minutes: **about one hour per job**, 42 jobs, 20 at a time: about 3 hours for the run.

## 0.99.0: the designed voices (job `voices` of `models-5.yml`)

- **What**: 7 languages x 6 voices x 3 styles = 126 clips, designed from the descriptions in `design-voices.py` with the
  VoiceDesign 1.7B Q8_0 GGUF (pins: group `qwen-voicedesign` of `models-5-sources.json`, same repo and commit as `qwen`) and
  qwentts.cpp at its pinned commit. `design-voices.cpp` is a small tool on the engine's public interface (`qwen.h`: it loads the model
  once and writes mono 24 kHz 16 bit WAV); it is built in the job next to the engine pack's libraries (the compute modules are found
  beside the program) and runs on the processor. `design-voices.py make` checks each clip (5 to 25 s, RMS above 0.01, no run of 10
  samples at full scale), designs a failed clip once more with another seed, then fails the job; it writes `read-aloud-voices-<lang>.zip`
  (36 files + `voices.json`: model, license Apache-2.0, descriptions, "no real person's voice").
- **How to run** (the release must exist): dispatch `models-5.yml` with `voices=true`. The `state` job then switches every other job
  off; `voices` (matrix of the seven languages, read-only) -> `voices-catalog` (read-only: `make-catalog.py voices` adds the seven
  `voicepack` entries to the release's own catalog.json) -> `voices-publish` (write; no checkout; uploads the zips and the catalog with
  `--clobber`: a run again replaces a language's zip). Nothing else of the release changes. The run time of a language is not known
  (CPU, 18 clips of 5 to 25 s; the job's limit is 300 minutes).
- **After a run** (by hand): download the release's `catalog.json`, run `python3 tools/models/make-catalog.py models-json
  resources/ai/models.json --catalog catalog.json` (fills `size` and `sha256` of the seven `voices-<lang>` entries; until then they are
  `0` and `""`, and `tests/models5_tests.py` fails with the list of the unfilled ones), replace `tools/models/models-5-catalog.json` with
  that catalog.json, run `python3 tools/gen-resources.py` if the build asks, commit.
- **In the program**: `readaloud::installVoicePack` (core/ReadAloud.cpp) unpacks with `ZipReader` only names of `voicePackNames()`
  (no folder, no path, no name twice) into `read-aloud-voices/<lang>.new`, then swaps it for `<lang>/`; `AiDownloads` calls it after the
  zip's SHA-256 was checked and a Qwen model's download is followed by `ensureVoicePack(effectiveLanguage)`; the Read Aloud page calls it when
  the language is chosen; the panel calls `removeVoicePacksIfNoQwen()` after a delete. `languageHasVoice` decides the default language.
  A pack entry with `size` 0 / no SHA-256 is "not published yet" (no download, `ensureVoicePack` does nothing).

## 0.99.0: the release models-5 (`models-5.yml`, `tools/models/`)

- Files: `models-5.json` (every catalog field except size and SHA-256), `models-5-sources.json` (pins of the Hugging Face
  files: commit, size, SHA-256), `pocket-voices.json` (the licensed voices), `fetch-hf.py`, `convert-ppocr.py`,
  `make-wordlists.py`, `convert-pocket-tts.py`, `make-catalog.py` (`build` for the catalog job, `models-json` writes
  `resources/ai/models.json`). Suite `models5` keeps them, the workflow and the program's catalog in step.
- **Handwriting model**: kraken's PP-OCRv6 small (Apache-2.0; the file has 13,065,380 bytes = about 3.24 M parameters, which is what
  the model card says; the paper's 5.2 M is not this file; the script prints the count of the network it builds). The network's
  source is taken from `kraken==7.2` installed with `--no-deps`: kraken's package initializer imports Lightning and more, so the
  script loads `lib/ppocr` as a package of its own. The file's metadata says line height 96 (the card's 128 px is the paper's);
  the backbone's last `avg_pool2d(kernel_size=(h, 2))` reads h from the tensor, so the export keeps the height fixed and the width
  free (the export patches `F.avg_pool2d` so that h is a plain number; input widths are multiples of 8, because the network pads each stage by the width's remainder and a trace fixes that for one width; `dynamo=False`; kraken needs torch 2.9 or newer, where the new exporter is the default). The first runner run (2026-11-27) failed in the export (the pooling's Gather node, fixed as said) and the Pocket TTS conversions failed at the tokenizer (sentencepiece 0.2.3's model file was made with protobuf 7.36 and refuses an older runtime, the converter's requirements pin 4.x: the workflow installs `protobuf>=7.36.1`; the second run still failed on 6.33); both failures were hidden by a pipe to `tee` (no pipefail), so the artifacts lacked the files and only the catalog job noticed. The measured parameter count is 3,216,543 (3.22 M). the script stops on a shape or text
  difference between ONNX Runtime and PyTorch and on a largest difference of 0.001 or more.
- **Word lists** are Latin-script words only (wordfreq's lists hold some other scripts, e.g. Chinese words in the Indonesian one).
- **Pocket TTS**: the engine finds a preset voice by name in the mmproj (`voice.<name>` tensors); `kyutai/pocket-tts-without-voice-cloning`'s
  language folders carry 27 voice states each, and llama.cpp's converter turns the states of the folder `embeddings/` into those
  tensors, so only the licensed ones are staged. Licenses per voice follow the README of `kyutai/tts-voices` (VCTK and Alba
  MacKenna: CC BY 4.0; Voice-Zero, voice donations and Kyutai's own recordings: CC0; Expresso and EARS: non-commercial, left out;
  voices whose recording that README does not name: left out; juergen: never). The model is the 16-layer one of each language.
- The dispatch input `pocket` (default on) turns Pocket TTS off: the catalog job then runs without it (`make-catalog.py build --without-pocket`) and the five models are listed without checksums ("not published yet"). A published release is never changed, so Pocket TTS would then come with a later release.
- Published 2026-11-27 (run 46013112875, 73 assets, every size and SHA-256 equal to the release's own digests): `tools/models/models-5-catalog.json` is its catalog.json; `resources/ai/models.json` is made from it. Each Pocket TTS mmproj holds 20 voices (the staged ones; the mmproj has 50.8 MB because it has no voice encoder).
- A release asset may have less than 2 GiB: the largest file (Qwen 1.7B Q8_0) has 2,079,448,256 bytes, so no file is split.
  `catalog.json` is uploaded last: a stopped upload is finished by the next run, which skips what is there.
## 0.100.0: Speech Transcription 1.11, the one model and the add-on "Transcription Model"

- **Audit fixes (TRANSCRIPTION-1 to 15).** `main()` handles `--check-asr-model` before `maybeRunInstalledCore` (a check is no start of a program update:
  it would count as one and switch the update off); the add-on starts it through `$APPIMAGE`, at low priority, with `oom_score_adj` 1000 and no stderr.
  A run is only complete when nothing failed: `Worker::failed` -> `onError` -> `SpeechTool::m_runFailed`; `finishRecordingText` then drops the `.part`,
  keeps the recording and the queue is cleared; deletion after the text only with a text and never past a failed `moveToTrash`. `EngineInterface::cancel()`
  sets `Holder::cancel` (the model's `tp.cancel`) and skips waiting pieces; `WavWriter::write` returns false on a failed write and the engine ends the
  recording with a message (also for a microphone that stops, `QAudioSource` state and an 8 s watchdog). One WAV reader: `core/WavRead.h`. A model file
  of the add-on counts while size and modification time (`mtime` setting) equal the checked ones. Open: the WAV file is still read in the window's
  thread (in blocks, no whole-file copy), and the panel's file look-ups stay in the window's thread (only while the panel is shown).

- **No live mode.** `SpeechTool` records only (`startRecording` = record to a WAV); the text is written by `transcribeRecording` / `transcribeAll`,
  cancelled by `cancelTranscription`. `migrateSettings()` (settingsVersion 2) drops `mode`, `writeIntoText`, `source`, `otherAddress`, `modelFile` and
  sets `model` to the one id. `SpeechLogic`'s catalog has one entry; the plugin links no Qt Network.
- **The model** is the program's catalog entry `whisper-large-v3-turbo-q8` (`resources/ai/models.json`, `tools/models/make-catalog.py` keeps "asr" entries);
  `CatalogFile::url` is an absolute https address used instead of the release address (`QB_AI_MODEL_SOURCE` still wins in tests). `AiDownloads` adds the
  hint "Another model can be installed via add-on." to a failed download of an "asr" model. `ai::removedModelFiles()` always appends the files in
  `<data>/tools/speech-transcription/models`.
- **ToolHost 1.4** (`apiVersion()` 140): `showAiModels(kinds, select)` opens `AiModelWindow`. A plugin must test `apiVersion() >= 140`.
- **A provider add-on**: `SpeechTool::providedModelFile()` takes the file named in the settings of tool `transcription-model` (`file`, `size`, `checked`)
  only when `host->contentDirs("transcription-model")` is not empty (installed and enabled) and the file still has the saved size; else
  `catalogModelFile()`. The add-on's window checks a file with `transcriptionmodel::readHeader` (ggml magic, vocabulary, English-only refused) and then
  runs `<program> --check-asr-model <model> <wav>` (`core/AsrCheck.*`, prints `OK <text>` or `ERROR <reason>`, needs at least 3 words) so a crash
  ends only the check. Android cannot start that process: the add-on does the format check only there.
- Test helpers: `tests/speech_test_model.h`; the fake engine (`tests/fakeqbai`) treats a file with the ggml magic as a model whose marker at offset 48
  makes it crash (`CRASH`), fail to load (`FAIL`) or answer empty (`EMPTY`).

## 0.99.0: Speech Transcription 1.10 (the AI engine instead of its own whisper.cpp)

- **Layout.** `libqb-speech-impl.so` no longer links whisper.cpp or ggml: it gets the engine from the host (`ToolHost::aiEngine`,
  `QBAI_API_VERSION`) and calls the C table of `tools/QbAi.h`. `SpeechApi.h`: `EngineSettings::device` ("auto", "cpu",
  "gpu:<name>") replaces `gpuIndex`; `threads`, `careful` and `unloadMinutes` are gone; `computeDevices()` is gone (the tool's
  list is `ToolHost::aiDeviceChoices()`); `setHost()` is new, called by the tool right after the library is created. The stage
  script and CMake need whisper.cpp's folder only for the test recording `samples/jfk.wav`.
- **One `Holder` for the model.** The live pieces, the model check and the speed test share one loaded model (mutex in `Holder`).
  The registry id is `speech-transcription:<model id>` (`ToolHost::toolOfModel` takes the part before the colon). Every load
  asks `requestModelLoad` (with `modelMessage` around it), then `modelLoaded` (a failed load: `modelUnloaded`); each piece calls
  `modelUsed`. **Pitfall**: `requestModelLoad` waits for the main thread, so the program's request to unload
  (`ToolModels::unloadModel`, main thread) must never wait for the worker: `Engine::unloadModelOfId` only tries the mutex and
  answers `false` ("in use") when it cannot take it. A blocking wait here would be a deadlock (the same one ai1 met in the
  engine's job lock).
- **Engine interface 2** (`tools/QbAi.h`, `QBAI_API_VERSION` 2): added at the end, so version 1 is a prefix. `qbai_get_api(1)` returns a
  table with `size == QBAI_API_V1_SIZE`; `qbai_get_api(2)` the whole one with `detect_language`. `AiEngine::ensureLoaded` accepts
  version 1 (an older engine package still works for Read Aloud); the add-on asks `aiEngine(2)` and falls back to `aiEngine(1)`
  (then "Careful" and the language choice do nothing and an unlimited language is "auto"). Transcribe params of version 2 are read
  only when `size` reaches them (`QBAI_TRANSCRIBE_V1_SIZE`). The add-on passes `beam_size` 5 for Careful, `no_speech_max` 0.6 and
  `suppress_nst` for the silence guard (whisper's no-speech probability per segment), `no_timestamps` and `no_context` as 1.9
  did; the two-language choice is `speech::chooseLanguage` on `detect_language`'s probabilities, as in 1.9 (for translation into
  English, for "keep the original" and for Careful). The fake engine (`QBAI_FAKE_LANG`, `qbai_fake_detects`) follows.
- **Model files.** `installedModelFile()` is the add-on's own download first, else the program's catalog entry `whisper-<id>`
  (`ToolHost::aiModelFile`, `<id>` from `speech::catalog()`); `ownModelFile()` is what Remove and the replace step touch. The
  catalog's ASR entries (models-5) must use these ids.
- **minApp and the update file.** `addons::compareVersions(minApp, programAfter)` in `UpdateCheck.cpp`: an add-on offer needs the program
  version the writer has after the same check (a program update offered as `ProgramUpdate` counts; a new AppImage does not,
  as the writer has to install it first). So 1.10 reaches a 0.95.0 installation only with the update to 0.99.0, and
  `addons::inspect` refuses a package with a higher `minApp`. Checked in `v0990m`.
- **Microphone permission** (`QMicrophonePermission`, in `startAudio`): granted at once on Linux and Windows; on Android the
  first recording asks and does not start (the writer presses Record again). `keepRunning("recording")` is set from the start of
  a recording (live or Record only) until it stops. `recordOnly()` is Android's default (`Q_OS_ANDROID`, `QSysInfo`, or the test
  switch `QB_SPEECH_ANDROID`).

## 0.99.0: Translation Helper 1.6 (tool interface 1.3, CTranslate2 4.9.1)

- The add-on's `third_party/quillbinder/ToolApi.h` is the program's 1.3 header again (copied whole). `TranslateTool` also
  implements `ToolModels` (`Q_INTERFACES(... ToolModels)`). With `host->apiVersion() >= 130` (`hostHasRegistry()`, decided at
  each call: the checks switch the fake host's version) `engine()` returns a `RegisteredEngine` that wraps the real engine:
  `load` asks `requestModelLoad("translation-proofreading:<catalog id>", title, memoryMB in bytes, "ram")` (one entry per model,
  however many slots hold it), calls `modelLoaded` or `modelUnloaded`, and puts `modelMessage(true/false)` around the change;
  `run`, `variants` and `alternatives` call `modelUsed` (`run` at each batch). The host's calls come from the worker thread and
  block until the main thread has answered; `unloadModel` runs on the main thread and answers false while any panel is busy.
- The add-on's own memory check (`loadProblem`) and its unload timer are for 1.2 only; with 1.3 the program's rule decides and
  its reason reaches the writer through the load's error text. `threads()` is `aiThreads()` with 1.3.
- The options page shows the two fields only for a 1.2 program; with 1.3 a label (object name `tpSharedSettings`) names the
  program's page. No call opens it (`showOptions` opens a tool's own section only).
- Pitfall: `slots` is a Qt keyword (macro) in a class with `Q_OBJECT` headers included: do not use it as a variable name.
- CTranslate2 4.9.1 is the Linux engine only (`Engine.cpp` `version()` says 4.9.0 on Windows and Android, whose recipes did not
  change). The pack line of the new recipe hash is in `tools/deps-packs.txt`.

## 0.94.0: the full AppImage's installation window

- `quillbinder --install-folder <folder>` (`FullInstallWindow.*`, `runInstallFolder`, called from the first loop of
  `main()`): `addons::installBundled(dir, log, error, progress)` runs in a thread beside a window (logo, bar in kB, message
  "Installing N add-ons (M MB)..."); without `DISPLAY`/`WAYLAND_DISPLAY` (or with `QB_NO_DIALOGS`) it runs without the window.
  `addons::installBundledDue()` says whether anything is left (marker `full-addons-installed-<version>`). The AppRun that
  `packaging/linux/build-full-appimage.sh` writes makes this one call and keeps the marker rules.
- `tools/download-page.py`: a file `full-addons-size` (bytes) in the folder of the release's names adds "about N MB of disk
  space" to the Linux card; the release workflow does not write that file yet (the script has only file names).

## 0.93.1: Qt PDF's own source, the official entry's folder, the generic font names

- **Qt PDF** is, since Qt 6.12, a Qt Extensions module released with Qt WebEngine under a version of its own
  (6.140.0 for Qt 6.12: `QB_QTPDF_VERSION` in `CMakeLists.txt`); Qt's super-repository no longer has qtwebengine at
  v6.12.1, so `qt-everywhere-src-6.12.1.tar.xz` holds no Qt PDF source. `tools/collect-licenses.py` lists "Qt PDF" (its
  libraries and `libqpdf.so`) as a part of its own and names `qtwebengine-everywhere-src-<QB_QTPDF_VERSION>.tar.xz` for
  it and its parts; `tools/collect-sources.py` fetches that archive from
  `download.qt.io/official_releases/qtwebengine/<major.minor>/<version>/src/` (the Qt Project publishes only an MD5
  list there, `md5sums.txt`: checked, and the SHA-256 printed); `tools/get-qt-licenses.sh` reads Qt PDF's parts from
  qtwebengine's tag `v<QB_QTPDF_VERSION>`. The list written anew for 0.93.1 also has the versions of Qt 6.12.1's own
  parts (the 0.93.0 list still had 6.12.0's), and Qt's test attribution files (`tests/` of a repository, e.g. the SBOM
  test entries of 6.12.1) are left out.
- **Official entries name a folder** (`folder`, and per Windows or Android block): `tools/addon-entry.py`'s
  `source_dir()`; `cache`, `run` and `sources` (`git archive <commit>:<folder>`) use it. The entry of Translation and
  Proofreading names `addons/translation-proofreading/source` and the commit that holds 1.3 with its packaging fix.
- **The generic font names**: `fontfaces::mapGenericFamilies()` (called by `install()`) adds a `QFont` substitution
  for "monospace", "serif" or "sans-serif" only where the name falls to the default font while its style hint gives a
  font of its kind (Qt for Android: `QAndroidPlatformFontDatabase::fallbacksForFamily` answers by the style hint);
  the compiler's `exportFamily()` gives the style hint too. On Linux fontconfig knows the names: nothing is mapped.

## Qt 6.12.1 and the runtime u2404-qt6.12-r2 (0.93.0)

- **Why a new runtime id**: Qt 6.12.1 brings newer libraries inside its own build: zlib 1.4, HarfBuzz 15.1.0, PCRE2 10.49,
  libpng 1.6.59, libjpeg-turbo 3.2.1, FreeType 2.15.0 and md4c 0.6.0 (read from the `qt_attribution.json` files of qtbase
  v6.12.1). The AppImage carries them; a program update (.qbpkg) runs on the libraries of the AppImage that is installed.
  `src/core/UpdateCheck.cpp` offers the program update alone when the runtime is the same, and the new AppImage only when
  it differs, so the runtime id is `u2404-qt6.12-r2`, with `APP_RUNTIME_SINCE` 0.93.0 (`QB_QT_VERSION` 6.12.1).
- **Qt PDF**: Qt 6.12.1 has no Qt PDF of its own. The Qt pack (`tools/get-qt.sh`) takes it from the "Qt Extensions" release
  for Qt 6.12 (Qt WebEngine 6.140.0; Qt's repository folder is still 6.12.0). Quillbinder uses no Qt private headers on
  Linux (only `src/android/MobileWindows.cpp`), so nothing else depends on the exact patch version.
- **Add-ons with libraries** name the runtime and `minApp` 0.93.0: `tools/make-package.py` fills both (`runtime`, and
  `minApp` = `APP_RUNTIME_SINCE` when the manifest has a lower one), the manifests of the add-ons with libraries carry the
  0.93.0 too (Translation and Proofreading has it in `addons/translation-proofreading/manifest.json` and
  `source/packaging/manifest.json`, which must stay equal; suite `v0920` checks it against `QB_RUNTIME_SINCE`). Each
  rebuilt add-on got its last version number raised (Translation and Proofreading stays 1.2 until its own change).
- **Release text** (`tools/addon-entry.py notes`): the warning "Quillbinder X to 0.91.2 does not know add-on keys" appears
  only when the package's `minApp` is below 0.91.3; an add-on built for r2 needs 0.93.0 and has no such sentence (suite
  `v0913`).
- **FFmpeg 9.1** (security watch issue: eleven High findings up to 9.0.2): `tools/get-ffmpeg.sh` takes
  `https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz` (Ubuntu's pool has 9.0.2 only). Sonames stay (avcodec/avformat 63,
  swresample 7, swscale 10, avutil 61), the configure switches and the patch of `tools/build-ffmpeg.sh` were read against
  tag n9.1 (no change needed; libpostproc is gone as before). The SHA-256 pin starts empty: then
  `tools/verify-ffmpeg-source.sh` accepts the archive only with a good release signature (`.asc` and
  `https://ffmpeg.org/ffmpeg-devel.asc`) of the key `KEY_FPR` (stops and prints the fingerprints it found otherwise)
  and prints "pin this". The first run of `deps.yml` prints it (step "Build", group "FFmpeg source archive"); it goes into
  `SHA256` of `get-ffmpeg.sh` in a commit of its own, then the pack line into `tools/deps-packs.txt`. Media Playback and
  Extra Video and Audio Formats are 2.1 (the engine's `version()` too).
- **The translator pack** (`deps-pack.sh`, name `translator`): `build/translator-deps/install` and the license files
  that `make-addon.sh` copies (the list `TP_LICENSES`, checked by the suite `deps`). `get-translator-deps.sh --recipe`
  still prints the hash of `build-deps.sh` for the release's cache. Each pre-release's text comes from
  `deps-pack.sh about <name>`.
- **Baseline on 6.12.1** (before these changes): every suite passed except `secwatch`, `v0920` and `v0913`, which followed
  from the new runtime.

## Read Aloud's small voices, Pocket TTS and Phonon (0.102.0, item 199; in place of Kokoro)

- **Parts**: `engines/qbvoice/` (Rust, the crate `ptts` 0.8.4 from crates.io with `xn`) builds `libqbvoice`; `src/tools/QbVoice.h` is its C
  interface, version 1 (repeated by hand in `src/lib.rs`: a change to one belongs into the other). `pocket.rs`, `text.rs` and `tensors.rs` are adapted
  from Kyutai's pocket-tts 4.0.1 (`rust/`, MIT): upstream `ptts` reads Pocket TTS' weights but not the voices Kyutai publishes per language
  (the state of the attention after the model heard the voice, about 6 MB each). `phonon.rs` uses `ptts::synth`. Pocket TTS runs with 8-bit
  linear layers made at load (`Q80F32`); its settings per language (characters taken out or replaced) are in `text_options()`.
- **The program's side**: `src/core/VoiceEngine.*` opens the library with QLibrary; `ai::Model` routes the kinds `QBAI_TTS_POCKET` (5) and
  `QBAI_TTS_PHONON` (6) to it (`loadSmallVoice`, `synthesizeSmallVoice`). A model is a folder; a voice is the file `voice-<name>.safetensors`.
  The catalog's `voices` lists six names in the order Female 1 to 3, Male 1 to 3. The writer's liveliness is kept as a temperature of
  Qwen3-TTS (0.9): the small voices get it in relation to their own.
- **Which model reads**: `readaloud::chooseEngine()`: Automatic takes the biggest Qwen3-TTS that a graphics card holds (or that was measured faster than
  real time), else Pocket TTS, else (English, Pocket TTS slower than real time) Phonon. `Settings::model` names only a size of Qwen3-TTS.
  The memory figure of 0.6B (2,400 MB; 2,900 before 0.103.0) is calculated from parts measured on a processor: weights 1,270 MB, the
  attention's memory 448 MB (28 layers, 8 heads of 128, 4,096 positions, 16-bit), the reading of the reference clip up to 290 MB, decoding
  in short pieces 170 MB, and room. It was never measured on a card.
- **Package**: `tools/build-qbvoice.sh linux` builds `libqbvoice.so.1` (x86-64-v2) and `libqbvoice-avx2.so.1` (x86-64-v3; `xn` chooses its 8-bit kernels when
  it is compiled) into `<build>/qbvoice`; `addons/voice-engine/stage.sh` packs them; `ui/AiDownloads` installs it after the first small voice.
- **The voices**: only those whose recordings' license is stated (VCTK CC BY 4.0, Voice-Zero, Unmute's own and donated recordings CC0;
  `tools/models/pocket-voices.json`), never cosette and jean (non-commercial), juergen, rafael, giovanni, lola and daan. Picked 2026-12-10 by a
  speech recognizer (Whisper small) over two sentences per voice and language: the six with the fewest errors, three high and three low voices.
  Phonon's: gradium/phonon-voices (Apache-2.0). Files come from Hugging Face at fixed commits, checked by size and SHA-256.
- **Speed** (a VM with 4 cores, no AVX-512): Pocket TTS 6 times, Phonon 8 times faster than real time; loading 0.35 s and 0.05 s; 380 MB and 225 MB of
  memory at the peak.
- **Windows and Android** still build the package `kokoro-engine` (`engines/kokoro`, `tools/get-espeak.sh`); their 0.102.0 replaces it
  (cargo-ndk and MSVC as in `tools/build-qbwan.sh`; there is an Android build recipe in gradium-ai/xn-ptts, `android/build.sh`).

## The security watch (2026-11-21)

- **What**: `.github/workflows/security-watch.yml` runs `tools/security-watch.py` once a day (04:37 UTC) on the
  parts in `tools/security-watch.json` (Qt, FFmpeg, whisper.cpp, the translator's libraries, OpenSSL and Hunspell
  for Android and Windows, zlib, Monocypher, the libraries inside Qt's own build, the Ubuntu packages of the
  AppImage). It checks out only those two files, reads nothing else of the repository and writes nothing to it.
- **Sources**: `git ls-remote` of each part's repository (newer releases, and the commit of our tag); OSV.dev's
  querybatch (those commits; the Ubuntu packages in `Ubuntu:24.04:LTS`); Qt's list of known vulnerabilities on
  wiki.qt.io (`?action=raw`); each GitHub repository's published security advisories and the release notes of
  its newer releases; the CVE records of `CVEProject/cvelistV5` on raw.githubusercontent.com (ratings and versions).
  Only raw.githubusercontent.com and git can be reached from the session; the rest is tried on GitHub's runner
  (a push to `all/security-watch*` is a dry run that writes no issue). 0.93.0: when the repository had no commit for
  50 days (`QUIET_DAYS`), the report has a line "QUIET REPOSITORY" (GitHub stops a scheduled workflow after 60 days
  without activity); the commit's date is read through the API.
- **What is reported**: a finding for a version we ship whose deciding rating is High or Critical, or that CISA's
  SSVC marks as actively exploited. The deciding rating is Ubuntu's priority for its packages, else the maker's
  (the CNA's CVSS or its own scale, as OpenSSL's "Low"; the project's own GitHub advisory), else CISA's. A record
  for another product (GDAL's copy of zlib) is not the part's; a record without versions counts as affected unless
  Qt's list names only older fixes or its description says "before" versions we are past; a bound with letters
  (OpenSSL's 1.1.1zj) lies between its numbers.
- **Issues**: one per upstream project (or Ubuntu package), label `security`, assigned to the repository's owner;
  the keys of the findings are hidden in the issue (`security-watch-key:`, `security-watch-group:`), so a finding
  is reported once. A new finding for a project whose issue is still open becomes a comment on it; after the issue
  is closed, a new finding opens a new issue. The release named in `tell_when_released` (Qt 6.12.1) gets one issue
  of its own when its tag appears.
- **A source that cannot be read** (after three tries), a missing tag, too few entries in Qt's list or an OSV query
  that must find something (`osv_canaries`) and finds nothing fails the run: GitHub's notice of a failed run tells.
  GitHub's advisories and release notes are extras: when they fail, the run warns and goes on.
- **Keeping it in step**: a new version of a part goes into the watch list in the same commit; the suite `secwatch`
  compares each `pin` (a file and pattern, an entry of `resources/licenses/index.json`, or `comes_with` for the
  FFmpeg of Qt's Windows build) with the list, and the AppImage's Ubuntu packages with the license list.
- **Not covered**: the Windows runtime of Microsoft. (0.93.0 added, Linux entries: PDFium inside Qt PDF as the
  revision `1afaa1a3...` in Chromium 140.0.7339.264, which Qt WebEngine 6.140.0 is based on, watched as that Chromium
  version of github.com/chromium/chromium, OSV not asked, its flaws reach the watch only through Qt's list (module
  qtpdf); the ggml of whisper.cpp v1.9.5 as ggml 0.26.0, OSV not asked; the AppImage runtime type2-runtime 20251108. Each
  entry has a `note` that says what the databases know. A `pin` with `comes_with` names the part whose version it
  follows: `Qt 6.12.1` or `whisper.cpp 1.9.5`, and the suite checks it. The Windows and Android entries of Qt's parts,
  and Qt's FFmpeg for Windows, are left for their runs.) A public
  repository's scheduled workflow is switched off after 60 days without activity (GitHub sends a notice first).
- **The first dry run** (2026-11-21, 40 s): 14 findings in 4 projects would have been reported: FFmpeg 9.0.2 and
  Qt's FFmpeg 9.0.1 for Windows (11, up to 9.0.2, newer: 9.1), zlib 1.3.2 (gzwrite, fixed in 1.4), HarfBuzz 14.5.0
  (its WebAssembly shaper), PCRE2 10.48 (JIT with a regular expression from outside, fixed in 10.49).

## 0.92.0 beta (2026-11-20): the check for updates, the translator as one of the project's own add-ons

- **The rules** are `core/UpdateCheck.*` (no network, no windows): `readFeed` (the release key's signature over the
  file's bytes), `offersFor` (a program update when the runtime is the same and the file has one, else the new
  AppImage, the full one for the full version; add-ons only when installed, newer and fitting), `State`
  (`<data>/updates-state.json`), `toShow`, `applyDelay`, `applyIgnore`, `autoCheckDue`. The form of the file is in
  the header.
- **The network and the windows** are `ui/UpdateChecker.*`: no `QNetworkAccessManager` exists until a look runs.
  `startAutomatic` is called from `main.cpp` 4 s after the start, when no start window is open (not with
  `QB_NO_UPDATE_CHECK` set, which the scripted runs set). A plain GET: user agent "Quillbinder", no cookies, no
  cache, redirects only to https. Two tries (`QB_TEST_UPDATE_RETRY_MS`), then `MainWindow::showFadingNote`. HTTP 404
  is "no information" and quiet. A download is hashed while it comes in and must be the size and SHA-256 of the
  signed list; packages go through `addons::install(..., Unsigned::Refuse)`; `replaceOwnFile` swaps the AppImage
  (`$APPIMAGE`) and keeps `<name>.before-update`.
- **Test switches**: `QB_TEST_UPDATE_URL` (also allows `http://127.0.0.1:` downloads), `QB_TEST_UPDATE_NOW` (the
  clock), `QB_TEST_APPIMAGE`, `QB_TEST_NO_RESTART`, `QB_TEST_SIGNING_KEY` (as for packages). v0920 runs a small
  server inside the test.
- **The file** is made by `tools/update-feed.py` in the job `sign-checksums` of `release.yml` (signed with the
  release key, verified with the public one) and published by `download-page`; the Windows and Android workflows
  call `tools/keep-update-feed.sh` because the page is replaced as a whole. `packaging/update-feed/security.json`
  marks security versions. The address is built in: `https://shelin-boop.github.io/Quillbinder_Collection/updates-1.json`.
- **TLS**: the AppImage carries `plugins/tls/libqopensslbackend.so` since 0.92.0 (`build-appimage.sh`); OpenSSL 3 is
  the system's. A program update that runs on an AppImage before 0.92.0 has no TLS part: `QSslSocket::supportsSsl()`
  is false, the automatic look stays quiet and "Check for Updates Now" says why.
- **Translation Helper 1.5** (0.95.0, to-do items 101 and 102; details in the add-on's `source/DEVELOPING.md`, "1.5"): the
  add-on is renamed (id unchanged), translates between any two of eleven languages (two OPUS-MT models per language, a pair
  without English goes through English) and has a dictionary per language from kaikki.org. The data are on the release
  `models-4`, made by `.github/workflows/translator-data-4.yml` on GitHub's runner (push of a `linux/0.95.0*` branch that
  changes it, or by hand); `resources/catalog.json` holds placeholders until the run: the sizes and sums of the artifact's
  `catalog.json` are copied in, and the kaikki SHA-256 sums the run prints are pinned in the workflow. The official entry
  keeps the commit of 1.4 until 1.5 is released (name and summary are the new ones). Its own texts are compiled in
  (`translations/tp_<code>.ts`).
- **Translation and Proofreading 1.3** (0.93.0, to-do item 23; details in the add-on's own `source/DEVELOPING.md`, "1.3"):
  a word on its own (WordNet meanings built in as `resources/en-glosses.tsv`, made with the thesaurus by
  `tools/make-thesaurus.py`; the German dictionary, a data download "wiktionary-de" made by
  `tools/make-de-dictionary.py` from kaikki.org's extract, CC BY-SA 4.0 shown before the download), Swap and Translate
  back, `opus-mt-en-de`, the large model kept away from words and up to three words (catalog flag `forWords`). The data
  is on the release `models-3`, made by `.github/workflows/translator-data.yml` (push of a `linux/0.93.0*` branch that
  changes it; it does nothing when the release has the files; the job `publish` alone writes). Until the run, the
  catalog names the new files with `PLACEHOLDER...` sums (the add-on says "not published yet" and downloads nothing);
  after the run the sizes and sums of the artifact's `catalog.json` go in. `official-addons/translation-proofreading.json`
  still describes 1.2 until the release (`tests/v0920_tests.cpp` compares its version with the manifest).
- **Translation and Proofreading 1.2** is `addons/translation-proofreading`: `source/` is the add-on as a project of
  its own (unchanged from 1.1 but for the version and the model address `kRepo` in `src/ModelStore.cpp`), `stage.sh`
  builds it into `<build>/translator` and stages it with the add-on's `packaging/make-addon.sh`
  (`TP_STAGE_DIR`); exit code 3 without the engine libraries of `tools/get-translator-deps.sh`
  (`build/translator-deps`; the release workflow keeps them under the hash of `build-deps.sh` and fails when the
  add-on is missing). The models: releases `models-1`, `models-2` of this repository, copied in 0.92.0
  from the add-on's former repository; since 0.93.0 `.github/workflows/models-check.yml` (push the branch
  `models-check`) only compares the files of `catalog.json` with the two releases. The add-on's own checks need models
  and are not part of the suites. `official-addons/translation-proofreading.json` describes 1.2 since 0.93.0 (this
  repository, the commits of the 0.92.0 releases; its build lists still name the add-on's source folder
  `addons/translation-proofreading/source` as the root, which `addon-release.yml` does not check out: it builds an
  add-on of another repository). Since Windows 0.92.0 the Windows package is built with Quillbinder too (`docs/dev-notes/windows.md`), and
  the check for updates has its Windows way (the setup program) described there.

## 0.91.2: the download page per system, a compiler cache for the sessions (2026-11-15)

- **The download page takes each system's newest files.** Since the last number is counted per system (working rules,
  section 8), a Linux release can come without the Windows files of its number. `tools/download-page.py` takes
  `--also <folder> <tag>` (repeated, newest first): a system the release has no file for is taken from the first
  older release that has one, and its card names that version ("64-bit, version 0.91.1 beta"). The job
  `download-page` of `release.yml` passes every older `v*` release (`releases?per_page=12`). The old call (folder, tag,
  out) is unchanged; `release-windows.yml` still uses it (its own release always has its Windows files). `qb_v0902_tests`
  checks both. The README names each system's version and links Windows' own release.
- `tools/publish-release.sh` uploads every file of the sources folder but `SOURCES.txt` to the release
  `third-party-sources` (before: only `*.src.tar`, so Qt's `qt-everywhere-src-<version>.tar.xz` was left out).
- **The compiler cache for the sessions (P5, a trial).** `.github/workflows/ccache.yml` compiles the test build
  (`-G Ninja -DQB_TEST_SWITCHES=ON`, as in a session) and the AppImage's build (the flags of `build-appimage.sh`; a
  program update's build shares its objects: `CMAKE_INSTALL_PREFIX` is in no compile flag) through ccache, in a clean
  Ubuntu 24.04 container and in the session's folder `/home/claude/quillbinder_collection` (the test programs carry the absolute
  build and source folders as definitions, so another folder would never hit), with FFmpeg and whisper.cpp from their
  packs, starting from the last pack. It runs when what is compiled changes on `main`, on a `linux/` branch only with
  `[ccache]` in the commit message, and by hand; only its job `publish` writes the pre-release `ccache-linux`
  (`ccache-linux.tar`, its `.sha256`, `ccache-linux.txt` with the commit and ccache's figures) and then deletes the
  run's artifact. `tools/get-ccache.sh` (once per session, after `cloud-setup.sh`, **before the first configure**)
  installs ccache, writes `~/.config/ccache/ccache.conf` (`~/.cache/ccache`, 2 GB, `compiler_check = %compiler% -v`:
  the same Ubuntu compiler package on another machine gives hits), unpacks the pack and leaves
  `~/.config/ccache/quillbinder`, by which `CMakeLists.txt` sets `CMAKE_C/CXX_COMPILER_LAUNCHER` to ccache for every
  build of the tree (also those `build-appimage.sh` and `build-update.sh` configure). A build folder configured before
  that is compiled anew once (the command line changed). Get FFmpeg and whisper.cpp before the first configure, as the
  workflow does, or the media and speech plugins miss. Nothing changes where the file is not there (the public release
  workflow sets its own launcher).

## Build optimization, the Linux part (2026-11-15; no version of its own)

The working rules' section 10 (decisions D1 and D3) and the project document `claude/quillbinder-build-optimization.md`
(proposals P1, P2, P6, P7) say why. Nothing in the program changed.

- **Dependency packs (P1).** `tools/deps-pack.sh` makes a recipe for FFmpeg and for whisper.cpp: the build scripts
  (`get-ffmpeg.sh`, `build-ffmpeg.sh`, the patches; `get-whisper.sh`) by their SHA-256, the Ubuntu release, the
  processor type and the versions of gcc, nasm (FFmpeg), cmake, ninja and the Vulkan tools (whisper.cpp), and a
  format number of the pack's layout (`FORMAT` in the script: raise it when `pack` or `fetch` change). The recipe's
  SHA-256 names the pack. `.github/workflows/deps.yml` builds a pack in a clean Ubuntu 24.04 container
  (`QB_SKIP_QT=1 tools/cloud-setup.sh`, then the get-script with `QB_DEPS_PACK=0`) when a recipe file changes on
  `main` or a `linux/` branch (or by hand), and only its job `publish` (no checkout, no build) creates the pre-release
  `deps-<name>-linux-<first 16 of the hash>` ("not for downloading") with the `.tar.xz`, its `.sha256`, the recipe,
  the SHA-256 of every library and the build log; the release's text carries the line `pin: ...`.
  `tools/deps-packs.txt` pins each pack by its SHA-256, as `get-qt.sh` pins Qt: put the `pin` line there in
  a commit of its own. `get-ffmpeg.sh` and `get-whisper.sh` call `deps-pack.sh fetch` first: no pin for this recipe,
  no `gh`, a missing file, a failed download or another SHA-256 -> they build from source as before.
  `QB_DEPS_PACK=0` never downloads. First packs (2026-11-15, runs 43683385582 and 43685668664): FFmpeg 10.7 MB (recipe 21da73da...),
  whisper.cpp 11.9 MB (c9bcf42a..., with the test models); in the session each was fetched and unpacked in about 2 s (built from source on
  GitHub's runner: 10 and 11 min). whisper.cpp's pack came out byte for byte the same in two runs.
  **Every edit of a recipe file, a comment too, is a new recipe**: deps.yml then builds a new pack (10 to 11 runner
  minutes) and the session builds from source until the new `pin` line is in `tools/deps-packs.txt`; leave those
  files alone unless the build itself has to change. A pack brings only the finished folder, not the source folders
  (`build/ffmpeg-src`, `build/whisper-src`): what the tests need from whisper.cpp's source is copied into the folder
  by `get-whisper.sh` (`samples/jfk.wav`, `test-models/for-tests-ggml-{tiny,small,medium}.bin`, the empty models of
  `qb_v061_tests` and the system test). The pack is unpacked into the prefix asked for; the few `.pc` and `.cmake` files
  that name the build machine's prefix get the new one (the libraries find each other by `$ORIGIN` and sonames).
- **The page's deploy, waited for and tried twice** (2026-11-24; `release.yml`, `release-windows.yml`,
  `release-android.yml`). `actions/deploy-pages` lists the run's artifacts at once and may miss the one
  `upload-pages-artifact` has just uploaded (0.93.0: "No artifacts named github-pages-N were found", three runs in a row,
  the API listed it a little later). Before the deploy a step waits until `github-pages-<attempt>` is listed (every 10 s,
  at most 3 minutes, then it goes on); the first deploy has `continue-on-error`; after a 60 s pause a second deploy
  runs only when the first failed, and when it fails the job fails. The job has `actions: read` for the wait.
- **Page only, Linux** (`release.yml`, same idea as the input in `release-windows.yml`): for a release that is published
  while its page and update file are not. Inputs `page_only` and `from_run` (id of the run whose artifact
  `release-files` holds the signed `updates/updates-1.json` and `.sig`; artifacts are kept 3 days). The job `version`
  then builds nothing (it fails when the release of CMakeLists.txt's version does not exist), `publish` is skipped,
  `download-page` takes `release-files` from `from_run`, checks the file and its signature with
  `packaging/quillbinder-signing-public.pem` and makes and deploys the page as usual. Start it with
  `gh api -X POST repos/Shelin-boop/Quillbinder_Collection/actions/workflows/release.yml/dispatches -f ref=main -F 'inputs[page_only]=true' -f 'inputs[from_run]=<id>'`.
- **The release workflow (P2, D3).** `release.yml` keeps `build/ffmpeg`, `build/ffmpeg-full` and `build/whisper`
  in GitHub's cache under `deps-linux-<name>-<recipe hash>` (a new recipe is a new key, so it is built anew by itself);
  only the job `build` writes them, only on `main`, only after building them itself; `tests` only reads them; the
  signing jobs touch no cache. The release workflow never downloads packs (`QB_DEPS_PACK=0`: the audits
  want its third-party code built from pinned sources). Each run logs the SHA-256 of the
  FFmpeg and whisper.cpp libraries it used and whether they came from the cache. ccache (`/tmp/ccache`, 500 MB) for the
  AppImage build (`build`) and the test build (`tests`), each its own cache, written only on `main`. The input
  `fresh` of Run workflow (and every main-number release, x.0.0, by itself) uses no cache.
- **Resources once (P6).** `CMakeLists.txt` compiles `QB_RESOURCES_QRC` once into the object library `qb_resources`;
  the program (not the Android one, which keeps its own) and every test program take `${QB_RESOURCES_OBJECTS}`
  (`$<TARGET_OBJECTS:qb_resources>`) instead of their own copy. A new test program writes `${QB_RESOURCES_OBJECTS}`.
- **The download page's rerun (P7).** `upload-pages-artifact` and `deploy-pages` use the artifact name
  `github-pages-<attempt>`, so "Re-run failed jobs" works for `download-page` without deleting artifacts by hand.

## The runtime step: Qt 6.12, FFmpeg 9.0.2, fuzz tests, Apache-2.0 (0.80.0 beta)

- **Qt**: The Qt Company's own build of Qt 6.12.0 for Linux (aqtinstall 3.3.0, modules qtmultimedia qtimageformats
  qtpdf). The cloud session cannot reach download.qt.io: `.github/workflows/qt-linux.yml`
  installs it on GitHub's runner for a pushed branch `qt/<version>` and puts a tarball on
  the pre-release `qt-<version>-linux`; `tools/get-qt.sh` downloads it (SHA-256 pinned in the script) or, where
  download.qt.io answers (GitHub's runners, the release workflow), installs with aqtinstall. A new Qt version:
  push `qt/<version>`, pin the new sum, change `QB_QT_VERSION`, `APP_RUNTIME`, `APP_RUNTIME_SINCE`, `APP_RUNTIME_DATE`.
  Qt 6.12's Wayland plugin is one file (`libqwayland.so`); its FFmpeg backend links Qt Quick/QML/OpenGL (the media
  add-on carries them in `media/lib`, found through the plugin's RUNPATH `$ORIGIN/../../lib`); there is no GStreamer
  backend (the choice is listed as not available, a saved one falls back to FFmpeg).
- **Licenses**: `tools/get-qt-licenses.sh` (sparse GitHub checkouts of qtbase, qtsvg, qtimageformats, qtmultimedia at
  `v<version>`, qtwebengine-chromium at the commit of qtwebengine's tag or branch, ICU 73.2) then
  `tools/collect-licenses.py --qt-licenses build/qt-licenses <AppDir> resources/licenses` writes the list: Ubuntu
  packages as before, plus "Qt" (files of `/opt/qt`, `qtBuild`), "ICU (Qt's build)", every part of Qt's attribution
  files but those in `QT_LEFT_OUT`, and Qt PDF's parts. Source: `qt-everywhere-src-<version>.tar.xz` (the Qt
  Project's archive, `tools/collect-sources.py`, kind "qt").
- **FFmpeg 9.0.2** (sonames avcodec/avformat 63, avutil 61, swresample 7, swscale 10: what Qt 6.12's plugin needs),
  the original archive from Ubuntu's mirror (`tools/get-ffmpeg.sh`); `--disable-postproc` only where configure has it.
- **Fuzz tests**: `qb_fuzz_tests` (11 checks, about 10 s) and the libFuzzer harness `tests/fuzz/` (`-DQB_FUZZ=ON`, clang).
- **PDF metadata**: Qt 6.12's QPdfWriter writes an empty /Author itself; `addPdfNavigationEx` replaces existing
  entries of the keys it sets.
- **Qt 6.12 pitfalls** (found by the full run): QDom's default invalid-data policy is ReturnNullNode (a text node with
  a control character was left out; `TextUtil.cpp` sets AcceptInvalidChars before `main()`, `xmlSafeBytes` cleans the
  output); `QString::arg(char16_t)` writes the character, not a number (cast with `int(...)`); a dialog whose parent
  is a `Qt::Tool` window gets the main window as transient parent (`InputWatch::aboveToolWindow` sets the tool
  window at Show); `ItemsMimeData::retrieveData` must answer `QList<QUrl>`; line heights differ from Qt 6.4. Qt Multimedia 6.12 tries
  PipeWire first and crashes when libpipewire is there without `client.conf` (this machine): `core/AudioBackend.h`
  (`audiobackend::avoidUnconfiguredPipeWire`, called by both add-on engines) sets `QT_AUDIO_BACKEND=pulseaudio` then;
  a file is read in the background (`QtPlayer::m_playWhenRead`). Qt 6.12's PulseAudio input keeps at most 1024 frames
  in the server: v061 feeds its pipe source in 20 ms pieces (100 ms pieces lost two thirds of the sound).

## Tool interface 1.1, Speech Transcription (0.61)

- `src/tools/ToolApi.h` 1.1 adds to 1.0 without changing it: three functions at the end of `ToolHost` (a tool calls them
  only when `apiVersion() >= 110`), and the plugin-side interface `ToolExtension` (own IID; `toolhost::Host::extension()`
  asks the plugin object): inspector tabs (`Inspector::addExtraTab`, after Objects in the stack, buttons at the left of the
  row, kept in the state by key `toolTab`), toolbar buttons (`toolbars::setToolButtons`: part of the standard set; a
  toolbar the writer arranged gets each once, setting `toolbars/toolButtonsPlaced`; the arrow's menu set in
  `MainWindow::placeToolButtons` after every rebuild), a section in File > Options (`optionsPage()` "Section",
  `OptionsDialog::showToolSection`). Never change a 1.0 struct or function: the program reads tools built long ago.
- `plugins/tools/speech-transcription`: `libqb-speech.so` (the tool: commands, `TranscriptPanel`, the options, models and
  downloads with the checks) and `libqb-speech-impl.so` (`impl/SpeechEngine.cpp`: Qt Multimedia's `QAudioSource`,
  `SpeechLogic`'s `Segmenter`, whisper.cpp in a thread; `SpeechApi.h` between the two). `SpeechLogic.*` is Qt Core only
  (the tests compile it). whisper.cpp: `tools/get-whisper.sh` (v1.9.5, shared libraries, `GGML_BACKEND_DL` with all CPU
  variants and Vulkan; about 7 minutes on 2 cores) into `build/whisper`; the engine loads the compute modules from its
  `lib/` with `ggml_backend_load_all_from_path`. Translation: main language English and a fallback: every piece runs
  with `translate` (whisper translates only into English); the language of a piece is found first only for Careful,
  "keep the original" or another main language (an extra encoder run). Models: `SpeechLogic.cpp`'s catalog (SHA-1 of
  whisper.cpp's list; Small's and Medium's checked against the files on Hugging Face on 2026-11-08), saved in
  `<data>/tools/speech-transcription/models`; `QB_SPEECH_SOURCE` points the official source elsewhere (tests).
- The add-on brings Qt Multimedia (only `libQt6Multimedia.so.6`: the microphone needs no Qt Multimedia plugin) and Qt's TLS
  plugin; `addons/speech-transcription/stage.sh` exits with 3 when whisper is not built, and `packaging/linux/build-addons.sh`
  then leaves the add-on out. Icons of the add-on are in the program's icon set (Breeze: microphone, record, list).

## Release, sources, media formats (0.50)

- Project page: `APP_HOMEPAGE` in CMakeLists.txt (`QB_APP_HOMEPAGE`, `QB_SOURCES_URL` in AppInfo.h). The release
  `third-party-sources` there holds one `.src.tar` per third-party part (`tools/collect-sources.py`); every entry of
  `resources/licenses/index.json` names its file (`sourceFile`, `source`), and the add-ons' `stage.sh` write license
  notes that name theirs. `tools/collect-licenses.py --refresh` (run by `build-appimage.sh`) brings the list to the
  package versions of the build system and the runtime's commit; `--check` fails when the AppDir differs.
- Media: `tools/build-ffmpeg.sh <src> <prefix> base|full`; `tools/get-ffmpeg.sh` builds both (`build/ffmpeg`,
  `build/ffmpeg-full`). "Media Playback" 1.1 carries "base" (free formats only, list in the script); the add-on
  `media-extra-formats` ("Extra Video and Audio Formats") carries "full" in `media-extra/lib`, which
  `MediaEngine::preload` loads instead when it is installed and not disabled (`<addons>/state.json`). The player
  (`impl/QtPlayer.cpp`) looks at a file's streams with FFmpeg first and shows which formats need the extra add-on.
  `qb_m11_tests` installs both add-ons; `qb_v050_tests` checks the split (child runs: base, extra, off, removed).
- Releases are built and published by `.github/workflows/release.yml` in this repository only (the job
  `version` has `if: github.repository == 'Shelin-boop/Quillbinder_Collection'`).

## Translation Helper 2.0 (item 148, 0.100.0)

The add-on's work is split so that no widget is read in a worker thread. `Jobs.*` is a queue with one worker: one job runs, a new job
replaces the waiting one and asks the running one to stop (a cancel flag per job); results come back by id and the panel drops the
ones of an older generation. A model load cannot be interrupted: the panel shows "Stopped." at once and the worker finishes the load,
then skips the stopped job. `Work.*` (Qt Core and the engine interface only) has the request, the prompts, the run over the
sentences, the single word's lists and the other words; `Panel.*` builds a `Request` in the main thread and submits one job.

The fault of item 144: `Engine::run` held the engine's one non-recursive mutex for the whole run and called the progress report
inside it; the program's registry wrapper (`RegisteredEngine::use`) called `loaded(slot)` of the raw engine from that report, which
locks the same mutex, so the worker waited for itself (the status stuck at "Stopping..." or "Loading..." after the first batch).
Now the engine's mutex guards only its table of models and each model has its own `work` lock; the wrapper reads its own table.
`tests/LockingEngine.h` has the engine's locking (and the old one, `legacy`); `deadlockRegistryPath` stands still with the old
locking and the old wrapper.

One chat slot, "main", Qwen3 1.7B or 4B (setting `model`); OPUS-MT and CoEdIT are out of the catalog. Settings of 1.6 are moved by
`TranslateTool::migrateSettings()` (`settingsVersion` 2); `removedModels()` lists the files of the removed models (the program's
removed-files provider, `ai::setRemovedFilesProvider`, is meant to call it) and `removeRemovedModels()` deletes them. The licenses are
one text, `TranslateTool::licenseText()`, for Help > About. `resources/en-related.tsv` (made by `tools/make-related.py` from WordNet
3.0) gives the related words of an English word.


## Translation Helper 2.0, the audit's fixes (0.100.0)

- Closing (TRANSLATION-1): `JobQueue::shutdown` runs the event loop while it waits (the worker's host calls are blocking calls into the program's
  thread); `RegisteredEngine::close()` stops every call into the program first; `~TranslateTool` waits for the worker (up to 60 s, a load cannot be
  interrupted) and keeps the engine wrapper alive when the worker has not ended. Jobs capture a `QPointer` of the application object.
- Memory (TRANSLATION-2): `RegisteredEngine::load` unloads the slot's old model and tells the program before it asks for room;
  `unloadModel` refuses only while an engine call that uses the model runs (`inUse`), not while any job runs.
- The panel (TRANSLATION-3, 5, 6): `resultOutdated()` (a run, a pause or another text than the result was made for) switches off Copy, Into Editor,
  Translate Back and the word menu; menu choices carry `m_resultSerial`; `takeOver` takes a run or a pause along.
- Lookups (TRANSLATION-4): `TranslateTool::lookups()` is a second `JobQueue`; dictionaries are read outside `g_deMutex` and handed out as
  `shared_ptr`; `ensureDictionary` locks per language. Not done: a reverse index for `reverseLookup` (it still scans the lines, now in the lookup thread).
- Engine (TRANSLATION-7, 11, 14): `userTokens`/`systemTokens` encode the texts with `encodePlain`; a batch that was stopped comes back empty;
  `RunOptions::cacheSystem` is false for one-off prompts and at most two prompt states are kept per model (whether CTranslate2 bounds its own cache
  was not confirmed: its source is not in the session).
- Translation files: new texts get a German entry and an unfinished entry in the other nine `tp_*.ts` by hand; `tests/v0100q_tests.py` compares them.
