# Quillbinder 0.109.1 rc10 (Linux)

| | |
|---|---|
| Version | 0.109.1 rc10 |
| Release | tested |
| Tag | v0.109.1-rc10 |
| Source commit | 3db4394f1d17fc91aebef319b328b80e3aa38207, 2026-12-18 21:35 UTC |
| Previous release | v0.109.0-rc10, 3ec6b3813086114c890f142419c44af14f9137a4 |
| Commits | 4 |

## 1 Functionality

### Added
- **read-aloud-volume** (verified): The Read Aloud toolbar has a volume button that drops down a slider from 0 to 200 %, 100 % at first and kept between starts. A change is heard at once: what is queued and not yet played is queued again at the new volume; above 100 % a limiter holds the peaks at -1 dBFS. Files: `src/core/ReadAloud.*`, `src/core/ReadAloudAudio.*`, `src/ui/ReadAloudController.*`, `tests/fakeqbai/`. Suites: v0109a, v0100c, v0990n.

### Changed
- **quick-search-keeps-text** (verified): A click on a finding of the quick search opens the document at the found word, marked and selected, and folds the list up; the field keeps the searched text instead of being emptied. A click into the field drops the findings down again, made anew from the project; the list holds all findings and follows the text, and the X empties the field and the list. Files: `src/ui/MainWindowBars.cpp`, `src/ui/MainWindowSearch.cpp`, `src/ui/QuickSearchKeys.*`, `src/ui/TargetLineEdit.h`. Suites: v0109a, m8, fixes, v0106b.
- **story-arc-zoom** (verified): The Story Arc Analyzer's graph opens with the whole Draft across the window, and the zoom's left end is the whole Draft. The mouse wheel zooms around the mouse, the graph can be dragged left and right, and the document numbers are thinned out so that they stay readable. Files: `plugins/tools/story-arc/ArcPlot.*`, `plugins/tools/story-arc/ArcWindow.*`. Suites: storyarc.

### Removed
None.

## 2 UI, behavior, file formats, interfaces, protocols

### UI
- **quick-search-keeps-text** (verified): A click on a finding of the quick search opens the document at the found word, marked and selected, and folds the list up; the field keeps the searched text instead of being emptied. A click into the field drops the findings down again, made anew from the project; the list holds all findings and follows the text, and the X empties the field and the list.
- **read-aloud-volume** (verified): The Read Aloud toolbar has a volume button that drops down a slider from 0 to 200 %, 100 % at first and kept between starts. A change is heard at once: what is queued and not yet played is queued again at the new volume; above 100 % a limiter holds the peaks at -1 dBFS.
- **story-arc-zoom** (verified): The Story Arc Analyzer's graph opens with the whole Draft across the window, and the zoom's left end is the whole Draft. The mouse wheel zooms around the mouse, the graph can be dragged left and right, and the document numbers are thinned out so that they stay readable.

### Behavior
- **quick-search-keeps-text** (verified): A click on a finding of the quick search opens the document at the found word, marked and selected, and folds the list up; the field keeps the searched text instead of being emptied. A click into the field drops the findings down again, made anew from the project; the list holds all findings and follows the text, and the X empties the field and the list.
- **read-aloud-volume** (verified): The Read Aloud toolbar has a volume button that drops down a slider from 0 to 200 %, 100 % at first and kept between starts. A change is heard at once: what is queued and not yet played is queued again at the new volume; above 100 % a limiter holds the peaks at -1 dBFS.

### File formats
None.

### Interfaces
None.

### Protocols
None.

## 3 Dependencies

None.

## 4 Test cases

- Added: v0109a
- Changed: storyarc, v0100c
- Removed: none
- Other test files changed: `tests/CMakeLists.txt`, `tests/fakeqbai/FakeQbAi.cpp`

## 5 Test results


| Suite | Result | Note |
|---|---|---|
| addonentry | passed | 25 checks |
| audit1 | passed | 69 checks |
| deps | passed | 79 checks |
| fixes | passed | 35 checks |
| fuzz | passed | 15 checks |
| handover | passed | 43 checks |
| ls1 | passed | 165 checks |
| ls10 | passed | 143 checks |
| ls2 | passed | 90 checks |
| ls3 | passed | 139 checks |
| ls4 | passed | 270 checks |
| ls5 | passed | 276 checks |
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
| notesplain | passed | 22 checks |
| qb_tests | passed | 392 checks |
| saveas | passed | 58 checks |
| secwatch | passed | 89 checks |
| sticky | passed | 90 checks |
| storyarc | passed | 53 checks |
| stshard | passed | 35 checks |
| syncserver | passed | 44 checks |
| ui | passed | 180 checks |
| v0100a | passed | 49 checks |
| v0100b | passed | 37 checks |
| v0100c | passed | 121 checks |
| v0100d | passed | 14 checks |
| v0100e | passed | 84 checks |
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
| v0100q | passed | 12 checks |
| v0100r | passed | 22 checks |
| v0100s | passed | 33 checks |
| v0100t | passed | 39 checks |
| v0100u | passed | 35 checks |
| v0100x | passed | 9 checks |
| v0102a | passed | 48 checks |
| v0103a | passed | 57 checks |
| v0104a | passed | 40 checks |
| v0105a | passed | 69 checks |
| v0105b | passed | 29 checks |
| v0106a | passed | 86 checks |
| v0106b | passed | 82 checks |
| v0106c | passed | 9 checks |
| v0106w | passed | 34 checks |
| v0108a | passed | 71 checks |
| v0108b | passed | 42 checks |
| v0109a | passed | 30 checks |
| v017 | passed | 131 checks |
| v018 | passed | 56 checks |
| v019 | passed | 61 checks |
| v020 | passed | 122 checks |
| v021 | passed | 106 checks |
| v0211 | passed | 90 checks |
| v0212 | passed | 104 checks |
| v040 | passed | 52 checks |
| v0401 | passed | 26 checks |
| v0402 | passed | 89 checks |
| v0403 | passed | 57 checks |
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
| v0901 | passed | 77 checks |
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
| v0990h | passed | 116 checks |
| v0990j | passed | 161 checks |
| v0990k | passed | 82 checks |
| v0990l | passed | 215 checks |
| v0990m | passed | 39 checks |
| v0990n | passed | 131 checks |
| v0990o | passed | 63 checks |
| verlines | passed | 20 checks |
| w2 | passed | 21 checks |
| w3 | passed | 10 checks |
| w4c | passed | 5 checks |
| wan1 | passed | 32 checks |
| wan2 | passed | 60 checks |
| wan3 | passed | 83 checks |
| welcdark | passed | 6 checks |

## 6 Coverage gaps

- File without an entry: `CMakeLists.txt`
- File without an entry: `docs/i18n/de/manual.md`
- File without an entry: `docs/manual.md`
- File without an entry: `translations/quillbinder_de.qm`
- File without an entry: `translations/quillbinder_de.ts`

## 7 Known defects

None.

## 8 Changes without description

- `CMakeLists.txt` (changed): 4991e476 0.109.1 rc10: the quick search keeps its text, Read Aloud's volume, the Story Arc Analyzer's whole Draft (Linux)
- `docs/i18n/de/manual.md` (changed): 4991e476 0.109.1 rc10: the quick search keeps its text, Read Aloud's volume, the Story Arc Analyzer's whole Draft (Linux)
- `docs/manual.md` (changed): 4991e476 0.109.1 rc10: the quick search keeps its text, Read Aloud's volume, the Story Arc Analyzer's whole Draft (Linux)
- `translations/quillbinder_de.qm` (changed): 4991e476 0.109.1 rc10: the quick search keeps its text, Read Aloud's volume, the Story Arc Analyzer's whole Draft (Linux)
- `translations/quillbinder_de.ts` (changed): 4991e476 0.109.1 rc10: the quick search keeps its text, Read Aloud's volume, the Story Arc Analyzer's whole Draft (Linux)
