# Quillbinder 0.116.1 beta (Linux)

| | |
|---|---|
| Version | 0.116.1 beta |
| Release | tested |
| Tag | v0.116.1-beta |
| Source commit | ebb57d2e625702aa5caf4f119a5fc326c6e8013b, 2027-01-02 16:55 UTC |
| Previous release | v0.116.0-beta, 84a3c336e3be213ac28c0a4e507d825353d8cc3d |
| Commits | 3 |

## 1 Functionality

### Added
None.

### Changed
None.

### Fixed
- **series-title-at-once** (verified): Right after a series was started or joined, the field with its title was empty until the window was opened again. It shows the title at once now. The title was always kept. Files: `src/ui/SeriesUi.cpp`. Suites: v0116s.
- **two-changes-in-the-same-moment** (verified): When two devices changed the plot notes, the date, or the marks of the same scene, or the same character sheet, within the same moment, the change of one device could push out the other one without a question. Both changes stay now, and where two versions do not fit together, the writer is asked. The texts of documents were not affected. Files: `src/core/StoryBoard.cpp`, `src/core/StoryBoard.h`, `src/core/collab/ClientSession.cpp`, `src/core/collab/ClientSettle.cpp`, `src/core/collab/HostSession.cpp`, `src/core/collab/HostSession.h`, `src/core/collab/Reconcile.cpp`. Suites: v0116w, v0116g, v0116t, v0111q, v0114f.

### Removed
None.

## 2 UI, behavior, file formats, interfaces, protocols

### UI
- **series-title-at-once** (verified): Right after a series was started or joined, the field with its title was empty until the window was opened again. It shows the title at once now. The title was always kept.

### Behavior
- **two-changes-in-the-same-moment** (verified): When two devices changed the plot notes, the date, or the marks of the same scene, or the same character sheet, within the same moment, the change of one device could push out the other one without a question. Both changes stay now, and where two versions do not fit together, the writer is asked. The texts of documents were not affected.

### File formats
None.

### Interfaces
None.

### Protocols
- **two-changes-in-the-same-moment** (verified): When two devices changed the plot notes, the date, or the marks of the same scene, or the same character sheet, within the same moment, the change of one device could push out the other one without a question. Both changes stay now, and where two versions do not fit together, the writer is asked. The texts of documents were not affected.

## 3 Dependencies

None.

## 4 Test cases

- Added: none
- Changed: v0114f, v0116g, v0116h, v0116r, v0116t, v0116w
- Removed: none
- Other test files changed: `tests/check-counts.txt`, `tests/keys_fixture.h`, `tests/nas_fixture.h`, `tests/v0116_story.h`, `tests/v0116s_clicks.h`, `tests/v0116s_window.h`

## 5 Test results


| Suite | Result | Note |
|---|---|---|
| addonentry | passed | 25 checks |
| audit1 | passed | 69 checks |
| deps | passed | 79 checks |
| fixes | passed | 35 checks |
| fuzz | passed | 15 checks |
| handover | passed | 47 checks |
| ls1 | passed | 174 checks |
| ls10 | passed | 204 checks |
| ls2 | passed | 90 checks |
| ls3 | passed | 139 checks |
| ls4 | passed | 316 checks |
| ls5 | passed | 289 checks |
| ls6 | passed | 300 checks |
| ls7 | passed | 238 checks |
| ls8 | passed | 156 checks |
| ls9 | passed | 113 checks |
| lsr | passed | 132 checks |
| lsroute | passed | 15 checks |
| lsx | passed | 50 checks |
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
| qb_tests | passed | 401 checks |
| relgate | passed | 84 checks |
| saveas | passed | 58 checks |
| secwatch | passed | 90 checks |
| sticky | passed | 90 checks |
| storyarc | passed | 53 checks |
| stshard | passed | 38 checks |
| syncserver | passed | 60 checks |
| translator | passed | 120 checks |
| ui | passed | 180 checks |
| v0100a | passed | 49 checks |
| v0100b | passed | 37 checks |
| v0100c | passed | 121 checks |
| v0100d | passed | 14 checks |
| v0100e | passed | 85 checks |
| v0100f | passed | 61 checks |
| v0100g | passed | 56 checks |
| v0100h | passed | 34 checks |
| v0100i | passed | 72 checks |
| v0100j | passed | 95 checks |
| v0100k | passed | 39 checks |
| v0100l | passed | 27 checks |
| v0100n | passed | 37 checks |
| v0100o | passed | 59 checks |
| v0100p | passed | 38 checks |
| v0100q | passed | 13 checks |
| v0100r | passed | 21 checks |
| v0100s | passed | 33 checks |
| v0100t | passed | 39 checks |
| v0100u | passed | 36 checks |
| v0100x | passed | 9 checks |
| v0102a | passed | 48 checks |
| v0103a | passed | 57 checks |
| v0104a | passed | 37 checks |
| v0105a | passed | 83 checks |
| v0105b | passed | 29 checks |
| v0106a | passed | 93 checks |
| v0106b | passed | 92 checks |
| v0106c | passed | 9 checks |
| v0106w | passed | 34 checks |
| v0108a | passed | 71 checks |
| v0108b | passed | 42 checks |
| v0109a | passed | 30 checks |
| v0109b | passed | 34 checks |
| v0111b | passed | 110 checks |
| v0111f | passed | 147 checks |
| v0111i | passed | 53 checks |
| v0111n | passed | 155 checks |
| v0111q | passed | 82 checks |
| v0111r | passed | 97 checks |
| v0112b | passed | 42 checks |
| v0112g | passed | 54 checks |
| v0112h | passed | 76 checks |
| v0112n | passed | 418 checks |
| v0112p | passed | 63 checks |
| v0112r | passed | 17 checks |
| v0112t | passed | 116 checks |
| v0113c | passed | 55 checks |
| v0113d | passed | 123 checks |
| v0113k | passed | 122 checks |
| v0113n | passed | 262 checks |
| v0113s | passed | 269 checks |
| v0113u | passed | 64 checks |
| v0114b | passed | 104 checks |
| v0114c | passed | 516 checks |
| v0114e | passed | 71 checks |
| v0114f | passed | 215 checks |
| v0114l | passed | 69 checks |
| v0114o | passed | 47 checks |
| v0114r | passed | 82 checks |
| v0114s | passed | 65 checks |
| v0115a | passed | 52 checks |
| v0115b | passed | 49 checks |
| v0115h | passed | 99 checks |
| v0115j | passed | 79 checks |
| v0115k | passed | 28 checks |
| v0115n | passed | 117 checks |
| v0115t | passed | 15 checks |
| v0116e | passed | 52 checks |
| v0116g | passed | 105 checks |
| v0116h | passed | 111 checks |
| v0116r | passed | 561 checks |
| v0116s | passed | 278 checks |
| v0116t | passed | 117 checks |
| v0116u | passed | 30 checks |
| v0116w | passed | 235 checks |
| v017 | passed | 132 checks |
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
| v064 | passed | 99 checks |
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
| v0911 | passed | 48 checks |
| v0913 | passed | 32 checks |
| v0920 | passed | 106 checks |
| v0930 | passed | 72 checks |
| v0930b | passed | 36 checks |
| v0930c | passed | 19 checks |
| v0930d | passed | 90 checks |
| v0930e | passed | 38 checks |
| v0930f | passed | 50 checks |
| v0931 | passed | 30 checks |
| v0940a | passed | 38 checks |
| v0940b | passed | 86 checks |
| v0940c | passed | 49 checks |
| v0940d | passed | 100 checks |
| v0940e | passed | 90 checks |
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
| v0990f | passed | 239 checks |
| v0990g | passed | 61 checks |
| v0990h | passed | 112 checks |
| v0990j | passed | 159 checks |
| v0990k | passed | 82 checks |
| v0990l | passed | 215 checks |
| v0990m | passed | 39 checks |
| v0990n | passed | 131 checks |
| v0990o | passed | 62 checks |
| v1000a | passed | 43 checks |
| v1000b | passed | 49 checks |
| v1100a | passed | 39 checks |
| v1100t | passed | 215 checks |
| v1100z | passed | 49 checks |
| v1101l | passed | 203 checks |
| verlines | passed | 23 checks |
| w2 | passed | 21 checks |
| w3 | passed | 10 checks |
| w4c | passed | 5 checks |
| wan1 | passed | 32 checks |
| wan2 | passed | 60 checks |
| wan3 | passed | 83 checks |
| welcdark | passed | 6 checks |

## 6 Coverage gaps

- File without an entry: `CMakeLists.txt`

## 7 Known defects

None.

## 8 Changes without description

- `CMakeLists.txt` (changed): 7336738a 0.116.1: the window of a series shows its title at once (from Android)
