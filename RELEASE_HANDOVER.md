# Quillbinder 0.109.4 beta (Linux)

| | |
|---|---|
| Version | 0.109.4 beta |
| Release | tested |
| Tag | v0.109.4-beta |
| Source commit | fcea669b984f7b121b8bb58254984d660df80c37, 2026-12-23 19:34 UTC |
| Previous release | v0.109.3-rc10, e3c649107187726ee745d5b86da77d17c9c6c137 |
| Commits | 13 |

## 1 Functionality

### Added
None.

### Changed
- **version-0109-4** (verified): The version is 0.109.4 beta: the release candidates end (the writer, 2026-12-22: plain versions with beta and stable from now on, 1.0.0 stable), so the program, the release files, the download page, the README and the AppStream description say beta. Files: `CMakeLists.txt`, `README.md`, `packaging/linux/quillbinder.metainfo.xml`. Suites: v050, v060, verlines.

### Fixed
- **dictionary-keeps-names** (verified): Words added with Add to Dictionary in one project window stay in the list when another window adds one, and every window knows them as soon as the writer goes to it; before, the windows overwrote each other's words. A name now counts with a straight and a curly apostrophe alike, with an umlaut stored in either way, and in capitals at once. A word that could not be saved is tried again until the program is closed. Files: `src/ui/SpellChecker.cpp`, `src/ui/SpellChecker.h`, `src/ui/OptionsDialog.cpp`, `translations/quillbinder_de.ts`, `translations/quillbinder_de.qm`. Suites: v1000b, v0102a, v021.
- **enter-keeps-format** (verified): Enter on an empty line adds a line and keeps the format; before, it was ignored there and took the spacing, indent and font from the text typed after it. Enter over a selection that ends on an empty line replaces the selection; before, the text stayed and lost its formatting, its comments and its footnotes. The long text fields of objects and the notes of mind maps got the same fix, and Enter no longer changes a read-only text. Files: `src/ui/TextEditor.cpp`, `src/ui/ObjectsUi.cpp`, `src/ui/ObjectsUi.h`, `src/ui/MindMapScene.cpp`, `src/text/TextUtil.cpp`, `src/text/TextUtil.h`. Suites: v1000a.
- **focus-bar-stays-in-use** (verified): In focus mode the bar at the bottom stays while its zoom list is open or one of its sliders is held. Before, the list reached up beyond the edge where the bar hides, so the bar and the list closed as soon as the mouse went up to an entry, and the zoom could not be chosen with the mouse. Files: `src/ui/Windows.cpp`. Suites: v021.
- **letters-in-order-at-lock** (verified): In a document shared with Live Sync, a letter typed in the moment when the edit lock had just come but its answer had not yet reached the editor went in before the letters that waited for the lock ("aLptop" for " Laptop"). It now goes behind them, as on Android since 0.109.0. Files: `src/ui/TextEditor.cpp`. Suites: v0106b.
- **list-click-slip** (verified): A slow click on the first line in sight of a long list, or of the list of a choice such as a font list, chooses that line even when the mouse slips by a few pixels while the button is down. Before, Qt took the smallest move for a drag and scrolled the list by itself, so the click chose a line further up. Files: `src/ui/WindowCare.cpp`. Suites: v0901.
- **list-opens-at-chosen** (verified): The list of a choice (the fonts, for example) opens at the chosen line, also after it was closed without a choice. Before, it opened at the line that was lit last, with the chosen one out of sight. Files: `src/ui/WindowCare.cpp`. Suites: v0901.
- **mind-map-zoom-at-edge** (verified): The mouse wheel zooms a mind map around the pointer also at the edge of the board: scrolled to the end, with the pointer near a corner of the window, zooming in moved the point under the pointer away, as the board was not as large as the view had to go. Files: `src/ui/MindMapView.cpp`. Suites: v0100e.
- **not-underlined-kept** (verified): Underline switched off by hand inside a style that underlines (a script's Act Heading, for example) stays off after a Markdown project is saved and opened again; before, the style underlined it again. The Markdown form writes it as text-decoration:none, as Android has done since 0.109.0. Files: `src/text/TextProps.h`, `src/text/MarkdownIO.cpp`, `src/text/Styles.cpp`, `src/ui/TextEditor.cpp`. Suites: v0403.
- **own-change-told-again** (verified): In a project joined with Live Sync, words typed while the connection was broken for a moment no longer disappear when it is back: the sharing device tells the window's last change again, and the window took its older text for the document. A change that waited to be sent when the program was closed is read into the open document when it arrives after the next start. Files: `src/core/collab/ServiceClient.cpp`, `src/core/collab/ServiceClient.h`. Suites: v0105a.

### Removed
None.

## 2 UI, behavior, file formats, interfaces, protocols

### UI
- **dictionary-keeps-names** (verified): Words added with Add to Dictionary in one project window stay in the list when another window adds one, and every window knows them as soon as the writer goes to it; before, the windows overwrote each other's words. A name now counts with a straight and a curly apostrophe alike, with an umlaut stored in either way, and in capitals at once. A word that could not be saved is tried again until the program is closed.
- **enter-keeps-format** (verified): Enter on an empty line adds a line and keeps the format; before, it was ignored there and took the spacing, indent and font from the text typed after it. Enter over a selection that ends on an empty line replaces the selection; before, the text stayed and lost its formatting, its comments and its footnotes. The long text fields of objects and the notes of mind maps got the same fix, and Enter no longer changes a read-only text.
- **focus-bar-stays-in-use** (verified): In focus mode the bar at the bottom stays while its zoom list is open or one of its sliders is held. Before, the list reached up beyond the edge where the bar hides, so the bar and the list closed as soon as the mouse went up to an entry, and the zoom could not be chosen with the mouse.
- **letters-in-order-at-lock** (verified): In a document shared with Live Sync, a letter typed in the moment when the edit lock had just come but its answer had not yet reached the editor went in before the letters that waited for the lock ("aLptop" for " Laptop"). It now goes behind them, as on Android since 0.109.0.
- **list-click-slip** (verified): A slow click on the first line in sight of a long list, or of the list of a choice such as a font list, chooses that line even when the mouse slips by a few pixels while the button is down. Before, Qt took the smallest move for a drag and scrolled the list by itself, so the click chose a line further up.
- **list-opens-at-chosen** (verified): The list of a choice (the fonts, for example) opens at the chosen line, also after it was closed without a choice. Before, it opened at the line that was lit last, with the chosen one out of sight.
- **mind-map-zoom-at-edge** (verified): The mouse wheel zooms a mind map around the pointer also at the edge of the board: scrolled to the end, with the pointer near a corner of the window, zooming in moved the point under the pointer away, as the board was not as large as the view had to go.
- **not-underlined-kept** (verified): Underline switched off by hand inside a style that underlines (a script's Act Heading, for example) stays off after a Markdown project is saved and opened again; before, the style underlined it again. The Markdown form writes it as text-decoration:none, as Android has done since 0.109.0.
- **version-0109-4** (verified): The version is 0.109.4 beta: the release candidates end (the writer, 2026-12-22: plain versions with beta and stable from now on, 1.0.0 stable), so the program, the release files, the download page, the README and the AppStream description say beta.

### Behavior
- **dictionary-keeps-names** (verified): Words added with Add to Dictionary in one project window stay in the list when another window adds one, and every window knows them as soon as the writer goes to it; before, the windows overwrote each other's words. A name now counts with a straight and a curly apostrophe alike, with an umlaut stored in either way, and in capitals at once. A word that could not be saved is tried again until the program is closed.
- **enter-keeps-format** (verified): Enter on an empty line adds a line and keeps the format; before, it was ignored there and took the spacing, indent and font from the text typed after it. Enter over a selection that ends on an empty line replaces the selection; before, the text stayed and lost its formatting, its comments and its footnotes. The long text fields of objects and the notes of mind maps got the same fix, and Enter no longer changes a read-only text.
- **letters-in-order-at-lock** (verified): In a document shared with Live Sync, a letter typed in the moment when the edit lock had just come but its answer had not yet reached the editor went in before the letters that waited for the lock ("aLptop" for " Laptop"). It now goes behind them, as on Android since 0.109.0.
- **list-click-slip** (verified): A slow click on the first line in sight of a long list, or of the list of a choice such as a font list, chooses that line even when the mouse slips by a few pixels while the button is down. Before, Qt took the smallest move for a drag and scrolled the list by itself, so the click chose a line further up.
- **own-change-told-again** (verified): In a project joined with Live Sync, words typed while the connection was broken for a moment no longer disappear when it is back: the sharing device tells the window's last change again, and the window took its older text for the document. A change that waited to be sent when the program was closed is read into the open document when it arrives after the next start.

### File formats
- **not-underlined-kept** (verified): Underline switched off by hand inside a style that underlines (a script's Act Heading, for example) stays off after a Markdown project is saved and opened again; before, the style underlined it again. The Markdown form writes it as text-decoration:none, as Android has done since 0.109.0.

### Interfaces
None.

### Protocols
None.

## 3 Dependencies

None.

## 4 Test cases

- Added: v1000a, v1000b
- Changed: v0100e, v0105a, v0106b, v021, v0403, v0901
- Removed: none
- Other test files changed: `tests/CMakeLists.txt`, `tests/crashsafe/cs_component3.cpp`, `tests/crashsafe/cs_livesync.cpp`

## 5 Test results


| Suite | Result | Note |
|---|---|---|
| addonentry | passed | 25 checks |
| audit1 | passed | 69 checks |
| deps | passed | 79 checks |
| fixes | passed | 35 checks |
| fuzz | passed | 15 checks |
| handover | passed | 47 checks |
| ls1 | passed | 169 checks |
| ls10 | passed | 143 checks |
| ls2 | passed | 90 checks |
| ls3 | passed | 139 checks |
| ls4 | passed | 271 checks |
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
| v0100q | passed | 12 checks |
| v0100r | passed | 22 checks |
| v0100s | passed | 33 checks |
| v0100t | passed | 39 checks |
| v0100u | passed | 35 checks |
| v0100x | passed | 9 checks |
| v0102a | passed | 48 checks |
| v0103a | passed | 57 checks |
| v0104a | passed | 40 checks |
| v0105a | passed | 77 checks |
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
| v0990h | passed | 116 checks |
| v0990j | passed | 161 checks |
| v0990k | passed | 82 checks |
| v0990l | passed | 215 checks |
| v0990m | passed | 39 checks |
| v0990n | passed | 131 checks |
| v0990o | passed | 63 checks |
| v1000a | passed | 43 checks |
| v1000b | passed | 49 checks |
| verlines | passed | 20 checks |
| w2 | passed | 21 checks |
| w3 | passed | 10 checks |
| w4c | passed | 5 checks |
| wan1 | passed | 32 checks |
| wan2 | passed | 60 checks |
| wan3 | passed | 83 checks |
| welcdark | passed | 6 checks |

## 6 Coverage gaps

- File without an entry: `docs/i18n/de/manual.md`
- File without an entry: `docs/manual.md`

## 7 Known defects

None.

## 8 Changes without description

- `docs/i18n/de/manual.md` (changed): e9875284 "Add to Dictionary" keeps the names of every window (Linux); 70d068b0 Enter keeps the format of the text: on an empty line and over a selection that ends on one (Linux)
- `docs/manual.md` (changed): e9875284 "Add to Dictionary" keeps the names of every window (Linux); 70d068b0 Enter keeps the format of the text: on an empty line and over a selection that ends on one (Linux)
