# The window: toolbars, themes, editor, menus, options

Moved out of `CLAUDE.md` on 2026-11-15 (the index there lists every file); sections newest first. Search with grep and read only the section a job needs. A job adds its notes here as a new section at the top.

## 0.116.0: who appears where, the plot grid, the story timeline (`core/StoryBoard`, `ui/StoryWindow`, suites `v0116w`, `v0116g`, `v0116t`)
- **No word of the book is ever written by them.** `NameFinder` reads the texts, `story::Board` keeps what the writer notes in `tooldata/who-appears`, `tooldata/plot-grid`, and `tooldata/story-timeline` (one file for each scene `s-<document>.json`, each plot line
  `l-<line>.json`, each object's names `n-<object>.json`, and `calendar.json`). One file is one unit of Live Sync, so two people in two scenes never meet. `PathKind::ToolData`: older programs carry the files along and do not read them. The suites compare all
  texts of the project before and after.
- **Who is in a scene is not written into the object's sheet.** "Appears in" of the sheet is read, never changed: the sheet belongs to the series as well (`core/Series`), the scene only to this book.
- **The board writes 0.4 s after a change**, by `SafeSave`, and with every save of the project (so the backup has it). In a shared project a file reaches the folder when the host has confirmed it; until then the board's own content counts. `m_known` is the content in the
  folder as far as known: `readAgain(files)` joins three ways (known, mine, theirs), file by file. It never reads the whole folder again: a file on its way would look deleted.
- **Two versions of one file**: `joined()`. Both notes of a cell stay, one below the other; lists of names are joined; a mark, a color, and a place in the row are one click and get no question; a name, a date, and a length are one thing each and are never mixed. The
  same function without a common state is `mergeFiles()` for `Reconcile` (devices that were apart). Empty means a question, which `wordsOfFile()` and `titleOfFile()` put into words.
- **The folder of a sync program** (not shared): before a file is written, `takeOther()` reads it again. What another computer wrote there since is joined as above; where both changed one value, the one written here stands, and the other file goes into `settings/conflicts`
  first. A damaged file is kept there, too. If it cannot be kept, nothing is written over it. A copy that a sync program
  put beside a file ("s-...-LAPTOP.json") is known by its content (`fileOfContent()`: an id may look like such a name); its notes come into the board when the book is opened, and the copy goes into `settings/conflicts`.
- **Save As** closes the project without writing what is pending into the old folder: `Project::isLeaving()`, `Board::writeInto(new folder)`, `forgetUnsaved()`.
- **Undo** is the board's own (Ctrl+Z in the window), in steps of several files. A deleted document takes its notes along only when the Trash is emptied (`BinderModel::removePendingFiles`, `Board::forget`).
- **Names**: an index of the first word of each name, one pass over each text, one scene for each turn of the event loop; only changed scenes are read again. The rules (titles, family names that two share, endings, small letters, German nouns) are in the head of `NameFinder.h`.
- **On a tablet** (`windowcare::tabletMode()`): `forFingers()` gives every field and button at least 32 pixels, the panel is below the table in a narrow window, everything that a right-click or a double-click does has a button in the panel, and Enter in the calendar's
  window goes to the next field and never presses OK.

## 0.116.0: the revision pass (suite `v0116r`)
- **Parts**: `compile/PageBook` (the pages of a compiled PDF, laid out but not written: `PdfExporter.cpp` has both, so they look alike), `core/RevisionMarks` (the marks and their places), `ui/RevisionPages` (pages, marks, and the input on them),
  `ui/RevisionWindow` (the window and the bubble of a mark), `ui/RevisionList` (the list, used twice: compact in the window, whole in the inspector), `ui/MainWindowRevision.cpp` (commands, tab, the way to the text, the colors in the editor).
- **A mark is a file of its own**, `tooldata/revision/<id>.json`: the path class `ToolData`, which Live Sync, backups, and the cleanup carry since 0.113, so no version in use stumbles over it. Nothing is written before the first mark. A kind or a key that a later version writes is kept
  (`Mark::other`). Only the device that changes a passage writes its new place; the others find it again by themselves (`locate`), else two devices would write the same file at the same moment and the writer would be asked.
- **Finding a passage** (`revision::find`): the same words with the surroundings that fit best, then the region between the words before and after, then pieces of the passage that vote. In an open document the places follow `contentsChange`. Two things Qt does: it emits
  `contentsChange` only for a document with a layout (so `contentsChanged` is heard as well), and it emits `contentsChange(0, 0, all)` when a document gets its layout, although nothing was added (an editor shows it for the first time): `Live::characters` tells the two apart.
- **A passage that is gone** keeps its words and is looked for in the documents that were edited in the session (split, merge, cut and paste), and once in the whole project when the list is shown (`lookEverywhere`, one document at a time beside the window).
- **From the pages to the text**: `Compiler::setReading` notes for every paragraph the document and the position; `PageBook::spots` aligns what the format changed (quotation marks, capitals, dashes) with `alignTexts`. Files are never compiled with it.
- **Input** (`RevisionPages`): the events of pen, finger, and mouse come in by `pointerDown/Move/Up(Source, ...)`; what a stroke of the pen means is `placesOfStroke` (under, through, ring, side line). A finger marks only with **Finger Marks**: a tablet scrolls with a finger that
  moves at once. After a mark with pen or finger no text field takes the keyboard (the on-screen keyboard would cover half of the page).
- **Found on the tablet**: `QAbstractScrollArea` grabs Qt's own pan gesture for its viewport and scrolls with two fingers beside `RevisionPages::touch()`, so it is taken off (`ungrabGesture`); only a touch sent by way of the window shows it. A page of more than
  12 million points is painted straight away, all kept pictures have 36 million at the most (`keptPixels()`). A note is kept 1.2 s after the last letter (`RevisionBubble::m_noteTimer`); a field with the keyboard is never filled anew, so the cursor stays.
- **Colors in the editor** are extra selections below the search hits (`TextEditor::setRevisionRanges`), never formatting; light or dark is decided by the paper of each editor, because a project can have its own look.
- **The lower row in a narrow window** (`RevisionWindow::fitBar`): buttons may be squeezed down to 32 wide, so Qt cuts their words off without a sign. The row is measured with all words, without the list's, and without the finger's too, and drops as many as it has to; measured anew when the font changes.
- **The suite's parts**: `finding`, `staying`, `chance` (random editing), `elsewhere`, `pages`, `window` (used with mouse, pen, and finger), `look` (both languages, light and dark, 784 wide), `sync-plain`, `sync-sealed`, `sync-reader` (two devices). With
  `QB_TEST_DEVICE_PROGRAM_DESK=<a suite of an older version with keys_fixture.h>` the PC in the `sync` parts is that version.

## 0.114.0: Read Aloud fetches its voices, and the speed line (suite `v0114r`)
- **What went wrong** (the writer's PC, 2026-12-30: "Not measured yet.", "Voice not installed yet."): the packs of Qwen3-TTS came only after the model's own download, for the language of the settings, and when the language was changed on the page. With nothing
  saved, `effectiveLanguage()` took `QLocale()`, the computer's number format. English chosen on the page and then the model downloaded: only the German packs came, and nothing ever fetched the English ones.
- **Packs**: `AiDownloads::ensureReadAloudPacks(language, again)`. `again` is for something the writer did (page opened, model or language chosen, Measure, Play); without it a language whose download failed or was stopped is left alone (`m_packProblems`), so
  nothing asks the server in a loop. While another download runs, the language asked for last waits (`m_packsNext`). `voicesState()` and `voicesText()` are what the page and Play say. The page asks on its first `showEvent`, not when it is made: File > Options
  makes all pages. It does not ask on `changed()`: a pack removed by hand would come back at once.
- **First language**: `language::install()` tells `readaloud::setProgramLanguage()`. `Settings::load()` keeps the old language once (`readaloud/firstLanguage`) for somebody who could read in it.
- **Speed**: `ReadingSpeed` (the middle ratio, weighted by length) and `learnSpeed()` (when a reading may change the figure; the doubt after a first slow reading is `readaloud/measured/<id>/<device>-doubt`). `Session::testOwed()` is a test that a reading
  ended or refused; the page takes it up in `takeUpTest()`. After a reading that failed nothing is owed: the test would stand in the way of the next Play.
- **Play during a speed test**: Qwen3-TTS cannot be stopped while it takes in the voice's clip (half a minute and more on four processor cores), so a reading waits four times `kBusyMs` for a test, and `kBusyMs` for anything else.

## 0.112.0: the guide for the NAS server and encryption (`ui/NasGuide`, suite `v0112g`)
- Text: `docs/nas-guide.md` and `docs/i18n/de/nas-guide.md`, the same headings in both. It says what to press, so it names buttons of the program, of the
  server's page, and of the token's page: **a change of one of those texts, of the compose text, of the ports, or of the sketch's lights belongs into the
  guide, too** (`v0112g` compares the names of buttons with the two `.ts` files, and the ports with `nas-server/Dockerfile`).
- The compose text and the sketch are not copied into it. `tools/gen-resources.py` puts `nas-server/compose.yaml`, `compose-de.yaml` and the `.ino` under `:/nas/`, and the
  links `qb-copy:compose`, `qb-save:compose`, `qb-copy:sketch`, `qb-save:sketch` hand them out. So the program always has the sketch that belongs to its server.
- `ManualWindow` got `setLinkHandler` (links of a window's own; those that start with `qb-` look like buttons), `showNote` (a line below the text for
  15 s) and `setSearchHint`.
- Its last chapter says what was tried on real devices, with the date. Correct it when something more was tried.

## 0.112.0: the three papers of a project (`core/ProjectPapers`, suite `v0112p`)
- **Three settings, none follows another one** (the writer, 2026-12-28 08:34 CET, after a first form with one paper and ticks for what uses it: "we still need
  these three places ... printer settings to printer settings, editor settings to editor settings, compiler settings to compiler settings"). Each is set in its own
  place, and `PapersDialog` (File > Paper Size and Margins) shows them together. Both read and write by `ProjectPapers::ofProject` and `store`.
- **Page View:** `uiState["pageSetup"]`, `DocumentStore::pageSetup()`, as before. In the options it goes with "Show and change the look of" (`m_scopePapers`).
- **Printer:** `PrintSettings::page`. A project that never had print settings prints on the paper of Page View, as in 0.111; `store` writes the
  printer's paper down (`PrintSettings::storePage`, only the key `page`) before a change of Page View would change it.
- **Compile:** `CompileProjectSettings::paper` and `sheet` (`<Compile paper="own|always" sheet="A5" sheetWidth="148" ...>`, no attribute = the format's size, as before
  0.112; an earlier version ignores them). `own` leaves a format with a size of its own (neither A4 nor US Letter) alone, `always` does not; `compile::choosePaper`
  picks between them from a yes or no. Only `Compiler::build` uses it, by `compile::pageFor`; what File > Print Current Document prints has the page of the print settings.
- **New projects:** Page View's paper is `PageSetup::standard()`, the other two are in `AppSettings::newPapers` (`ProjectPapers::standard`), not in
  `PrintSettings::standardMap()`: projects without print settings of their own follow that map, and a paper for new projects must not change how they print.
- **Projects of the test versions of 0.112.0** (one paper): `paper="project"` without a `sheet` gets the size of Page View when the project is opened
  (`completeCompileSheet`), `ownPaper: false` in the print settings means Page View's paper until the page is stored once.
- `CompileDialog::compileTo` works with the project's settings, not with those in the window: a check presses **Save Settings** first.
- **Fields of a window that round** (`PageSetupDialog`, `PrintSettingsDialog`): what the writer did not touch goes back exactly as it came (`m_given`, `m_givenFields`).
  Without that, opening the window and pressing OK changed a margin in inches a little.

## 0.112.0: the Translation Helper's symbol

- One file: `addons/translation-proofreading/source/resources/icons/translation-proofreading.svg` (paths and strokes only, no `<text>`: a
  font may be missing). The add-on brings it in its folder `icons/`; the program has the same file as `:/icons/translation-helper.svg`
  (`tools/gen-resources.py`) for "Translation Helper..." while the add-on is not there (`MainWindowTools.cpp`, `toolIcon`). A change of
  the picture needs a new version of the add-on and both manifests. The suite v0940e compares the two and looks at the colors.
- It has colors that stand on light and dark bars alike, so there is no second file for the dark look.

## 0.111.0: the window's state before its geometry (2026-12-26, found while Windows was made)
- `QMainWindow::restoreState` on a hidden window that is to be maximized and does not fit keeps a copy of the state (`restoredState`) and applies it in
  the next `setGeometry`. `BarDock::load` takes every toolbar out and puts it in anew meanwhile; the copy then holds freed layout items, and the
  start crashes. In every version since 0.91.1. Without the maximized flag there is no copy, so the constructor restores the state first and
  the geometry after it.
- `v0911`, "a start with a maximized window": three starts, and the same in a process of its own on the platform "offscreen" (800 x 800 pixels), where
  it crashed at the second start (`QB_V0911_PART=maximized` runs that part alone).

## 0.111.0: a turned box needs its box's signals (issue #102, suite `v0106a`)

- `TurnedButton` (ui/TurnedBox.*) reads its text from its box at every paint and is told to paint by `QComboBox::currentTextChanged`.
  `MainWindow::refreshStatusBox` and `rebuildStatusBar` set the Status box under a `QSignalBlocker`: the lying box still repainted
  itself (Qt calls `update()` there), the upright one stayed as it was until the mouse came over it. The blockers are gone; they
  protected nothing, because the status is set on `activated` alone, which only the writer's choice sends. **Never block the signals
  of a box marked with `turned::mark...`**, or call `GripBar::refreshStandIns()` afterwards. Style, Font and line spacing are set
  without a blocker (`m_updatingUi`).
- A check that compares `turnedText()` with the box always passes, because it reads the box; `v0106a` keeps what the button **painted**
  last (`LastPainted`, an event filter on `QEvent::Paint`).
## 0.111.0: a font that is not on this device (`ui/FontBox`, suite `v0111f`)

- **`QFontComboBox::currentFont()` is the font shown, not the font asked for:** for a missing family Qt gives its substitute, and a window that
  wrote it back changed the text. `FontBox` keeps the family that was set (`setFamily`, `family`), shows it with "(missing)", tells of a
  change only when a writer made it (`familyChanged`), and drops the mark when the font arrives. Use it for every new list of fonts; for a plain
  `QComboBox` with "Automatic" rows there are `FontBox::showIn` and `familyIn`. Never take a family from `QFontInfo` to save it.
- `fontfaces::isMissing` is the one question for it (generic names such as "serif" are never missing; another design of the same font counts as missing).
- `FontDialog` lists the missing family first and keeps the text's own weight as an entry ("Weight 600").
- **Fonts given to Qt as bytes** (`addApplicationFontFromData`): Qt keeps the bytes with some faces only and has them as `:qmemoryfonts/<n>`;
  `separate()` fetches them (`bytesOf`), otherwise every face of a variable font came out as Regular. `layOutAnew` (ui/ProjectFonts) lays open texts
  out again with `setDefaultFont(defaultFont())`: that tells nobody of a changed text.
- **RTF names** in `\fonttbl` and `\stylesheet` are decoded like text (`\uN`, `\'xx`); before, "Überschrift" was "?berschrift" after reading.

## 0.110.0: what does not follow `zoom::` by itself (the writer's report of 2026-12-24, suite `v1100z`)

`zoom::attachFonts` sets the font of an area; the widgets in it inherit it. Three things do not, each found in the inspector:

- **A widget with a style sheet, and every widget in it.** Qt gives it the application's font (`QWidgetPrivate::naturalWidgetFont`). So: no
  style sheet where a palette or a few lines of painting do it (the strip of the Translation Helper), or a font size of its own from the
  widget around it (`takeSizeOf` in ObjectsUi.cpp), which `zoom::` scales.
- **The least size of a `QComboBox`.** Its `changeEvent` forgets `sizeHint` when the font changes, but not `minimumSizeHint` (Qt 6.12). The
  filter in Zoom.cpp sends it a `StyleChange` with every `FontChange`; so this holds for every drop-down list of the program. With
  `AdjustToMinimumContentsLengthWithIcon` it also keeps room for a picture of 16 pixels: `setIconSize(QSize(0, 0))` where there is none.
- **A size in points set by hand.** `QFont::pointSize()` is -1 where the system gives its font in pixels (Android). The Translation Helper took 10
  points then, for its four fields. It sets no size now; its own zoom of each pane, which never got the wheel (the application's filter comes
  before a widget's own), is gone, and the manual says so.

## 0.110.0: long texts and large Combined Texts (`SpellHighlighter`, `TextColumnView::setItems`)

- **The highlighter is no `QSyntaxHighlighter` any more.** Qt's `rehighlight()` calls `markContentsDirty` for every paragraph with
  formats, and each call makes `QTextDocumentLayout::documentChanged` walk the paragraphs behind it: the time grows with the square of
  the number of paragraphs (an edit block around it does not help, `markContentsDirty` goes to the layout at once). `pass()` sets the
  formats of all paragraphs with `QTextLayout::setFormats` first, skips those that stay the same, and marks the text once, from the
  first changed paragraph to the last. Typing goes the same way as with Qt's class (`contentsChange`; a word being composed keeps
  its look). `formatsOf(block)` says what a paragraph shows beyond its stored formats.
- **Three traps**, each with a check in `v1100a`: `setFormats` notes a change in the document (`documentChange`), which only
  `markContentsDirty` clears, and only when there is a layout: without `documentLayout()` first, the next key typed was reported as a
  change of the whole text (to Live Sync, to `DocMirror`). `markContentsDirty` in the middle of an edit block swallows the report of
  that edit: `pagelayout::inEdit()` (Qt's private header) puts the pass off until the edit has ended (`contentsChanged`). A pass
  itself sends no `contentsChanged`, so it is no edit.
- `TextEditor::setProjectDocument` attaches it before `setDocument`: the text is laid out with its marks and not a second time.
- **Combined Text**: `QWidget::show` of a child activates the layout of its visible parent, so 900 editors shown one by one had the
  column arranged 900 times. The column is hidden while it is filled and shown when all are in it. Each new editor gets the
  document's font and the column's text width before the document, which saves two layouts of each text.
- Measured on a cloud computer (4 cores, Xvfb), 0.109.4 and after: 80,000 words in 4,000 paragraphs opened 1553 and 148 ms, zoom step
  1870 and 277 ms, a pass over two long texts 1745 and 68 ms; Combined Text of 900 short documents 1676 and 429 ms, of 100 with
  150,000 words 838 and 460 ms; a key in a normal text 0.93 ms both. The absolute times differ from computer to computer.
- The Windows line also keeps a Combined Text of 32 to 256 documents in memory for a minute (`m_parked`, its 60d7854); not here.

## 0.109.4: faults found by the Android version, taken over (focus bar, lists, choices, mind map, not underlined)

- **Focus mode's bar** (`CompositionWindow`, `m_hover`): it hides when the pointer is more than 70 px above the bottom. Its zoom list
  opens upward (the bar is at the screen's bottom) and reaches beyond that edge, so the bar hid with the pointer on an entry and the
  popup closed with it; the same for a slider dragged a little high. The bar now stays while the list is open or a slider is down
  (Android 0.109.2 keeps it for the list as well). v021 moves the real pointer (`QCursor::setPos`): 3 checks fail without it.
- **A slow click on the first line in sight of a list** (`windowcare` filter, `kLineSlip` 8 px, from Android 0.109.2's `slipsOnLine()`):
  for `QAbstractItemView::mouseMoveEvent` the smallest move with the button down is a drag, and within `autoScrollMargin` (16 px) of the
  edge it starts the scrolling timer; plain Qt 6.12.1 on X11, a press on the first line in sight, 1 px of slip, release after 0.4 s:
  three lines up, in a `QListWidget` and in a `QComboBox` popup. Moves of less than 8 px from the press (below the 10 px of
  `startDragDistance`) are not given to a list's viewport (headers excepted); a drag goes on as ever from the eighth pixel. v0901.
- **A choice's list opens at the chosen line** (`windowcare` filter, `atChosen()`, from Android 0.109.2): `QComboBox::showPopup` scrolls
  to the view's current line, which the pointer and the keys move while the list is open and nobody sets back when it closes
  without a choice. Plain Qt 6.12.1 on X11: down 25 lines, Escape, opened again at line 35 with the chosen 10 out of sight. A press
  on the box and its opening keys (F4, Alt+Down, Alt+Up, Space) now set the view's current line to the chosen one first. v0901.
- **The mind map's wheel** (`MindMapView::setZoom`, Android 0.109.0): `updateSceneRect()` makes the board from the notes and what is
  in sight with the new zoom, and near its edge the scroll bars stopped short of where the anchor needed them; the scene rectangle
  now reaches as far as the view must go. v0100e: each corner, scrolled to the end, in and out, from 0.3, 1 and 3, a 900 x 600 and
  a 2400 x 1500 window: 24 of 48 moved (all zooming in) on 0.109.3, by 15 to 550 px of the board.
- **Not underlined inside an underlining style** (`props::NotUnderline`, Android 0.109.0, S-E04): as NotBold and NotItalic, set by
  `TextEditor::setUnderline`, kept by `styles::applyChars`, written to Markdown as `text-decoration:none` and read back. RTF kept it
  already (`\ul0`). v0403 goes through the editor's Underline: fails without it on 0.109.3.

## 0.109.4: Enter never goes to Qt in the text editor

- Qt's Enter (`QWidgetTextControl`, seen with Qt 6.12.1) treats an empty paragraph as the end of a list or a quote: when its format
  is not blank it makes it blank and adds no paragraph. With a selection it does so to all of it when the cursor's paragraph is
  empty, character formats included, and `props::NoteText` holds the words of comments and linked footnotes. A plain `QTextEdit`
  shows the same.
- `TextEditor::keyPressEvent` therefore handles every Enter without modifiers: the empty list item, the style's "next" style, else
  `text::insertParagraph` (the format of the cursor's paragraph without its page break and ruler). `ObjectTextEdit` and
  `NoteTextItem` ask `text::enterClearsFormat` and leave the rest to Qt. A new editor for formatted text needs the same.

## 0.106.2 rc8: the quick search's keys, extra toolbar rows, a toolbar beside a pane (items 259, 261, 266, 268)

- `quicksearch::skipHeadings` (`QuickSearchKeys.*`): an event filter on the completer's list, installed after the completer's own, so
  that Down and Up pass over the rows without `Qt::ItemIsSelectable` (the headings); Up from the first hit gives the field back.
- Place This Toolbar's pane entries: `QMenu::hovered` shows the line around the pane (`FocusLine::showPlace`), `aboutToHide` ends it.
- `BarDock` keeps `m_places` (what the writer chose) and `m_shown` (`barplaces::wrapped`: a row too long for the window goes on in
  a row of its own below); `arrange` and the drag work on `m_shown`; a Shift drag keeps the rows as they show.
- A toolbar the writer puts beside the binder or the inspector widens that pane by its width (`BarDock::movedByWriter`, emitted by a
  drop, `putAt`, `reset` and the View > Toolbars switches; `MainWindow::keepPaneBars` adds the side bars' change to `m_wideSizes` and
  takes it from the editor, which keeps 300 px). `placesChanged` alone (loading, a profile) only notes the widths, so a restart never
  widens a pane again (265). When the window becomes narrower, Qt's splitter shrinks the frames, toolbars included.
- `FocusLine` has `lineRect` as a property (the system test's driver reads it).
- `BarDock::placesOfWindow` reads every break as a row, then joins a row whose first toolbar is a wrap start (`m_wrapStarts`) to
  the row above it, top down: at the bottom edge the window's layout lists the rows from the lowest up, so its break stands on
  the row above a continuation. `MainWindow::followWindowShape` lets the dock refit and the layout activate before
  `arrangePanes`, so the upright sizes are applied in the room the panes really get.
- `TextColumnView::page`: where the scroll bar cannot move on, Page Up goes to the start of the first section and Page Down to
  the end of the last one.

## 0.106.1: the focus line only while a toolbar is dragged (item 260)

- `FocusLine` still finds the part with the keyboard (`part()`, `partWidget()`), but draws nothing for it: the line disturbed the
  writing. It shows only while a toolbar is dragged to a pane's side: `BarDock::placeChanged(int edge)` names the edge the drag
  would drop at now (-1: none, or the drag ended), and the window calls `FocusLine::showPlace()` with that pane's `PaneFrame`
  (the pane with its side bars) or nullptr. `lineRect()` is the drawn frame, empty while no toolbar is dragged. The window's
  edges, the top and the bottom have the drag's marker only. Checks: v0990d, v0990l (no line while working, the placing line's
  color in every theme), the system test case U-24 (a real drag over the editor and the binder, Esc, a drop, every theme).

## 0.106.0: toolbars at the panes' sides, kept tops, turned boxes; the icon bar's standard set; full screen (items 254 to 258)

- **254**: `barplaces::Edge` has ten places: `Top`, `Bottom`, `Left`, `Right` and the panes' sides `BinderLeft` ... `InspectorRight`
  (`isPaneEdge`, `paneOf`, `isRightSide`, `paneEdge`, `edgeName`; text lines `binderLeft|...` and so on, which 0.105.0 leaves out). In
  every column (an upright place) `Slot::lead` is the toolbar's **top** from the column's top (it was 0 there before); `tidy` sorts a
  column by it, `moved` with `Target::top` puts a toolbar at its top (`top < 0`: just after the column's last), and `columnTops` says
  where they show (pushed down when they would cover each other, moved up from the last one when the column is too short).
- Every upright place is a `SideBar` (`ui/SideBar.*`): the window's two edges sit in the central widget `windowMiddle` beside
  `mainSplit`; each pane is in a `PaneFrame` (`binderFrame`, `editorFrame`, `inspectorFrame`) with its two side bars, and the
  frames stand in the splitters (`MainWindow::paneFrame`; `paneWidget` is still the pane). A frame shows while its pane is in it and
  not hidden, so a pane switched off hides its side bars' toolbars without switching them off; the small interface takes the binder
  and the inspector into its panels and `arrangePanes` gives them back (`PaneFrame::takePane`). A side bar without a shown toolbar
  hides itself. `BarDock::setSideBars` gets them by edge; without side bars (a bare QMainWindow in the checks) the window's edges are
  Qt's areas as in 0.105.0. The drag: a column of a side bar takes the toolbar at the mouse's height (the grip under the mouse, a
  line marks its top); `kEdgeStrip` (10 px) just inside the window's middle part makes a column at the window's edge, the next
  `kZone` (28 px) inside each pane that shows a column at that pane's side; the note names the place.
- A toolbar in a side bar is not a child of the QMainWindow, and Qt gives it no grip: `GripBar` puts a strip of its own at its start
  (`barOwnGrip`, `ownGrip()`) on a `ParentChange`. `GripBar` also keeps a stand-in after each box marked with `turned::markList`,
  `markLabel` or `markField` (`ui/TurnedBox.*`) and swaps them on `orientationChanged`: Status, Style, Font, line spacing and the
  Profiles button as a `TurnedButton` with the value written top to bottom (a click opens the combo's items, the button's menu or the
  window's `fillStyleList`; a choice sets the combo and emits `activated` and `textActivated`), the Profiles label as turned text, the
  quick search and the size as icons that open a popup field (`quickSearchPopupField`: the completer's widget while it is open;
  `sizeSpinPopupField`).
- **257**: `appearance/iconBarStandard` (`AppSettings::iconBarStandard`, `iconBarStandardSet`), written by the Icon Bar window's **Save
  as Standard Set** (`iconBarSaveStandard`, at once); `ownStandardIconBar()` is the profile's set or the program's; the bar shows it
  while `appearance/iconBar` is not set; `resetToDefaults` keeps it. **256**: `profiles::builtInText()` has both keys.
- **258**: `MainWindow::followFullScreen` (on every `WindowStateChange`) hides the menu bar in full screen and shows
  `fullScreenMenuButton` (bottom left, above the bottom line; its menu `fullScreenMenu` holds the menu bar's menus and
  `leaveFullScreen`), and writes `window/fullScreen` and `window/maximizedBeforeFullScreen`; the start goes into full screen again
  when `app/reopenFullScreen` (File > Options > General > Startup) is on. `keyPressEvent`: Escape that nothing took (not in a line
  edit or spin box) leaves full screen. With the small interface the two keep the menu bar's state for each other
  (`m_menuBarBeforeFullScreen`, `m_smallMenuBarShown`). Every command with a shortcut is an action of the window, so the shortcuts
  work with the menu bar hidden (`v0106a` checks it).
- **255**: an outline's text may name `![...](outline:pictures/x.jpg){width=600}`; `outline::build` stores the picture in the project
  (`DocumentStore::importImage`); a missing picture is a warning and leaves the page without it. Checks: `v0106a`, system test U-32 to
  U-35.
- **Pitfalls found in the run**: Qt enables or disables the widget of a `QWidgetAction` that is shown or hidden; `GripBar::turn` puts
  back the state the program set, so a turned button (which follows its box's enabled state) is grayed only when its box would
  be. `profiles::computerId()` reads the id without pausing the project's settings layer: a `LayerPause` and its end read every
  setting anew (`BarDock::save()` asked for the id after every toolbar move, which re-highlighted every text and marked the
  project unsaved). The Status box also follows `EditorPane::currentItemChanged` (a link or the history).

## 0.105.0: toolbars at the side edges; handwriting learns the hand; the note paper (items 249, 251, 248)

- **249**: `barplaces::Places` has four edges (`top`, `bottom`, `left`, `right`); a column is a row of the left or right edge and keeps
  no lead (free space). `BarDock::arrange` adds columns from the edge inward; the drag's new-column zones are `kZone` px inside the
  central widget's left and right edges. The places are written under `BarDock::computerKey()`
  (`window/barPlacesOf/<computer id>/rows`) and, as before, `window/barRows` (the last ones written: the fallback of a computer that
  has none of its own). `profiles::writeFileFor` carries the other computers' keys over from the profile's file, so a profile used on
  two computers keeps both. `MainWindow::fillBarsMenu` has **Place This Toolbar** (`barPlaceMenu`, `barPlaceTop/Left/Right/Bottom`).
  Floating stays off. Checks: `v0105a` (`toolbarEdges`), system test U-31.
- **251** (`src/ui/handwriting/HandLearning.*`): step 1, `WriterHand` (the writer's words and letter mix-ups, `<data>/handwriting-hand.json`)
  ranks a word's candidates in `HandwritingController::textReady`; a candidate changes the reading only with a margin of 0.75. Step 2,
  `readHead` finds the model's last MatMul [D, classes] + Add [classes] in the ONNX file with a small protobuf reader of its own and
  writes a copy whose graph has the features as a second output (`OnnxRecognizer` opens that copy from memory); `train()` fits the
  rows of the labels the writer uses plus the blank (CTC, Adam, a pull to the model's weights), every 10th line held back, and the
  `PersonalLayer` (`<data>/handwriting-layer.bin`, tied to the model's SHA-256) is used only when it reads the held-back lines with
  fewer errors. `OnnxRecognizer::learnLater` starts it from 150 kept lines, again after 50 more, never on battery or while saving
  energy. `LearningStore::removeAll` deletes all of it. Checks: `v0105b` (a made-up model and writer; the real model with QB_HW_MODELS),
  system test S-H07.
- **248**: `text::readableAnnotation` measures against `text::notePaper()` (the theme's editor paper, set by `Theme::apply`), not the
  palette's Base, which a dark theme keeps dark while a light project's page stays light.

## 0.100.0: texts that lupdate cannot see (F6)

- `lupdate` reads only literal `tr()`, `QT_TRANSLATE_NOOP()` and `QCoreApplication::translate()` calls. A small wrapper such as
  `mine("...")`, `T("ctx", "...")`, `say("...")` or `dtr("...")` hides its text, and `lupdate -no-obsolete` then drops the entry.
- Keep the wrapper and mark the literal: `mine(QT_TRANSLATE_NOOP("qb::aboutdialog", "Text"))`, `T("ctx", QT_TRANSLATE_NOOP("ctx",
  "Text"))`. The context in the mark must be the one the wrapper passes to `translate()`. Nothing changes at run time (the macro
  yields the plain string).
- A wrapper must not be named `tr`: `lupdate` then parses `tr(QT_TRANSLATE_NOOP(...))` as a `tr()` call and loses the text (the
  presets wrapper is `ptr` for that reason). Use another name (`mine`, `say`, `dtr`, `ptr`).
- Check: copy `translations/quillbinder_de.ts`, run `lupdate -silent -locations none -no-obsolete -source-language en
  -target-language de src plugins -ts <copy>`, and compare: no live text may be dropped. Entries left over are old wordings.

## 0.100.0: less text on the settings pages (item 143)

- `ui/AboutDialog.*`: About is a tabbed window (`aboutBox`, tabs `aboutTabs`: About with `aboutText`, AI models with
  `aboutAiModels`). The AI part is HTML built from the catalog (`aiModelsHtml`), parts are anchors (general, readaloud, speech,
  handwriting, translation). `detailsLink(part)` makes the small link; `aiNoteRow(part)` the note line with it. Moved
  explanations are looked up with `QCoreApplication::translate` in their old context, so their translations stay where they were.
- `OptionsDialog.cpp` `condenseHints`: after the pages are built, a hint label over 100 characters is hidden and its text becomes the
  tool tip of the control before it; a long check box keeps its first part. Dynamic status lines use `aboutdialog::oneLine` (first
  sentence, else cut before " (" or at a word) with the whole text as tool tip. Plugins cannot call the program: Speech Transcription
  and Translation Helper carry a copy of `oneLine` and open About by calling the main window's slot `showAboutPart`.
- `ToolLicenses` (tool interface 1.4): a tool's `licenseText()` goes into the part "translation".

## 0.100.0: audit fixes of the AI models, downloads and Read Aloud

- **Leftovers** (`core/AiModelInfo.cpp`): the default list skips links, the program's own folders (`read-aloud-voices`, `read-aloud-styles`, any `*.new`) and a catalog id's folder. Anything that removes a folder goes through `ai::removePathNoFollow()`
  (`core/AiCatalog.*`): a link is unlinked, never followed. `AiModelWindow::removeLeftovers()` removes the ticked rows only and asks first (`setConfirmRemove(false)` in tests).
- **Packs**: `AiDownloads::ensureReadAloudPacks(lang)` = voice pack, else style pack; `finish()` chains Qwen model -> voice pack -> style pack. Add a pack kind: unpack it in `nextPiece()` next to `voicepack` / `stylepack`.
- **Download rules** (`AiDownloads::nextPiece`): only status 200 / 206 write bytes (`m_badStatus` drops the body of anything else); a kept `.part` is bound to its file by `<file>.part.for` (the file's SHA-256);
  a failing piece shortens the `.part` to its own `fileOffset`; hashing of kept data calls `breathe()` (`processEvents` without user input every 4 MiB); the engine package goes into a `QTemporaryDir` (`m_engineDir`), opened `NewOnly`.
- **Memory text**: `ai::fitsOnACard()` asks `ModelMemory` for the cards the engine reported (known after the engine was loaded once).
- **Engine choice on the page**: `AiModelForm::setAutomaticEngine(true)` adds the first entry "Automatic" to the form's engine menu (`engineChosen(key)`, `setEngineChoice`); the page maps the key to `Settings::engine`, shows `chooseEngine().text` in `raEngineReason`, and `showEngine()` hides what `controlsFor(small)` (the small voices; Kokoro before 0.102.0) says is missing and fills the voice list from `controls.voices`. `Controller` shows the reason when Automatic picks a small voice and on `Session::engineChanged`.
- **Read Aloud**: `resolveModel(.., onlyInstalled=true)` returns an installed model even when its memory is not free now; `fitOf` counts a loaded model as fitting;
  `audio::sanitize()` runs on every sentence the engine returns; the pronunciation list is limited in `normalized()` (`kMaxEntries`, `kMaxWord`, `kMaxSpoken`) and `Session::start` re-splits sentences longer than 600 characters after the respellings.

## 0.100.0: Read Aloud's page, voices (presets) and the pronunciation dialog (items 136 and 138)

- **Options**: `OptionsDialog::SReadAloud` (before `SExtras`) is a top point with the sub pages `Voice` (`ui/ReadAloudPage.*`) and `Pronunciation`
  (`ui/PronunciationPage.*`); the page is no longer under `SGeneral`. The icon row's cell width is computed from the longest name (`QFontMetrics`), the icons are 26 px,
  the row scrolls (`ScrollBarAsNeeded`, minimum width at most 640 px) instead of forcing the window wide. Keep the cell width computed when a point is added.
- **Presets** (`core/ReadAloudPresets.*`, no windows): ids `builtin:<lang>:<voice>:<style>` (18 per language, made, not stored) and `own:<n>`; the writer's own presets,
  the ticks of the built-in ones and the hidden ones are JSON / lists in `readaloud/presets/*` of the program's settings (per computer). `Settings` holds the values in use
  (`speedRate`, `presetId`), a preset only copies them in (`presets::apply`); `Settings::load` gives an old 0.99.0 setting (no `presetId` key) the built-in preset of its voice and style.
  The toolbar's drop-down (`Controller::fillMenu`) lists `presets::toolbarList(effectiveLanguage)`; its action names are `readAloudPreset:<id>`. A preset is greyed by
  `pointAvailability()` as before.
- **The page's buttons act at once** on the presets (the Options window's Cancel does not undo them); the language, the preset chosen and the controls are kept by `apply()`.
  Changing the language chooses the same voice of the new language (`presets::counterpart`).
- **The model part** is `AiEngineBar` + `AiModelForm` with `setLanguageRowAllowed(false)` (the page's own language list has the program's languages). The engine row of the form appears
  by itself when the catalog has a second speech engine (Pocket TTS and Phonon since 0.102.0): that is the place for the engine choice; the page has no other engine setting.
- **Pronunciation**: `PronunciationPage` keeps a copy of the open project's list (`look::project()`), `apply()` writes `Project::setPronunciations` and `Session::setPronunciations`;
  `Controller::start()` passes the project's list to the session at every start. `PronunciationDialog::play()` reads the respelling through `Session::shared()` with the list set empty for that call;
  without `modelUsable()` the button is struck through and the click opens `AiModelWindow::open({"tts"})`. The hints are `PronunciationDialog::hintFor(lang)`, one `tr()` text per language.
- **Removed models' files**: `MainWindow::createReadAloudBar()` calls `ai::setRemovedFilesProvider` with `readaloud::removedModelFiles()`.
- Suites: `v0100j` (new); `v0990n` follows the new menu and page (presets in the menu, no model menu on the page).
## 0.100.0: the full text of a cut-off message, the mind map's wheel and right button, the crash S-I06

- **Cut-off messages** (item 134): `FullMessageDialog` (`ui/FullMessageDialog.*`, `showFull(parent, text)`: non-modal, deleted on close, one at a
  time, at most 90 % of the program's window) is opened by `FooterStatus::mousePressEvent` and `MessageLine::mousePressEvent`. `FooterStatus`
  keeps `m_cutText` in `render()`: the full text while the note is elided or a mark, or the save text with its tooltip text while it is a
  mark (`cutText()`); a mark that has a link still runs the link (the old rule). `MessageLine` shows at most 3 lines (`kMaxLines`; the label has
  a maximum height) and `isCutOff()` compares the lines the text needs; an uncut message is ended by the click as before.
- **The mind map's mouse** (item 139, `MindMapView`): `wheelEvent` always zooms (angleDelta.y / 120 steps of 1.15, around the pointer; the
  steps of a touchpad are small, so the zoom is smooth); the right button: `mousePressEvent` sets `m_rightState = 1` (not inside the note
  being edited, whose text keeps its own menu), `mouseMoveEvent` turns it into 2 (moving the map) after `startDragDistance()`, and
  `mouseReleaseEvent` without a move calls `showContextMenu` itself when the platform sends the menu at the press
  (`QStyleHints::contextMenuTrigger() == Press`, Linux); `contextMenuEvent` ignores a mouse-caused event while the right button is down, and
  for the rest of the event round after a move (`m_suppressContext`, for platforms that send it at the release); a keyboard-caused one is
  untouched (the menu key).
- **S-I06**: `~NoteItem` cuts the text item's signals (`focusLost`, the document's `contentsChanged`) and clears `m_editing` before Qt deletes
  the children: the focus-out Qt sends to a child that has the focus reached `MindMapScene::endEditing`, which found the dying note in
  `m_notes` and asked it for its text cursor.

## 0.100.0: the AI model menus and the download window (item 135)

- Parts (each header has the API in its first comment): `ui/AiModelForm.*` (drop-down lists engine / language / size from the catalog's kinds), `ui/AiModelWindow.*`
  (the download window; `AiModelWindow::open(kinds, page, select)`, one window per list of kinds, empty list = all functions without the voice and style packs),
  `ui/AiEngineBar.*` (the engine line of `AiInstallPanel` as a part of its own; `AiInstallPanel` itself is unchanged, Read Aloud and Speech Transcription still use it
  until their packages switch), `core/AiModelInfo.*` (fit, size on disk, leftovers).
- **Fit** is the rule of `ModelMemory` (80 % line) with the computer's RAM from `sysmem::ram()` (tests inject it with `setFakeRam`): `TooLarge` when the model alone is
  over the line, `FitsAfterUnload` when the memory in use now plus the model is over it. A graphics card's memory is not part of it (the engine reports it only when a model loads).
- **Leftovers**: default = every folder of `<data>/ai-models` that is no catalog id. The core's list of removed models (package P3; it may also name files outside that
  folder, such as transcription models) is handed in with `ai::setRemovedFilesProvider()`; `removeRemovedFile()` removes only what the current list names.
- **Modality**: a window opened from a modal page (File > Options, the Handwriting install dialog) is `Qt::WindowModal` for that page's window (otherwise the page,
  being modal, would block it); from a modeless page it is not modal. It is a `QDialog` with a Close button, so Android's Back closes it (tablet fit entry `models`).
- **Resume** (`AiDownloads`): a stop (Cancel, a lost connection, an incomplete body) keeps `<file>.part`; the next `download()` skips finished parts of a file in parts
  (SHA-256 of the region checked again; the last part always goes through the piece that places the file), hashes the kept bytes of the stopped piece and asks with
  `Range: bytes=N-`. Answer 206 (its `Content-Range` must start at N) continues; any other status (200, a local file) restarts that piece; 416 restarts it too. A hash
  mismatch, a body larger than announced or a write error removes the partial file. Engine packages are not resumed (temporary folder, small).

## 0.99.0: the format bar and the mind map (`NoteFormatTarget`)

- `src/ui/NoteFormatTarget.h` is the interface; `MindMapController` implements it, `NoteFormatTarget::forWidget(focusWidget)`
  finds it from the widget with the keyboard (a `MindMapView`). Keys are the bar's action keys; the mind map enables only
  bold, italic, underline, strike, textColor(Auto), the four alignments, fontBigger/Smaller, size, clearFormat (a note has no
  font, highlight, list or superscript). In editing, the toggles act on the selected words, the rest on the whole note.
- `MainWindow` asks it first (`noteTargetNow()`: the mind map with the keyboard, kept while the keyboard is on a bar or in a
  popup; the `fmt` lambda and `updateFormatBar`), and follows `MindMapController::formatStateChanged`. The font, size, line and
  style fields stay greyed for notes (their handlers are in `MainWindowBars.cpp` and act on the editor).

## 0.99.0: pitfalls found by the first full test

- Read Aloud's toolbar is shown from the start at the end of the first row, so suites that count the eight old grip bars
  (v0910, v0911) switch it off first; Profiles and Labels are hidden by default.
- A child widget that connects to `QApplication::focusChanged` (the focus frame) lives on after `~MainWindow`'s body: cut the
  connection in the destructor (`FocusLine::stopListening`), as `m_focusLinks` does (suite v0930b).
- `readaloud/` keys are program-only in `settingslayer::programOnly`; the page's boxes are marked with `optstore::mark`.
## 0.99.0: texts with numbers (the translation check)

- A number in a sentence goes into a plural text: `tr("%n word(s)", "", n)`, never `text::plural()` or two texts for the
  unit word ("words"/"characters" after `%1`). The translators write the plural forms of their language; the English
  source reads "%n word(s)". English has no translation file, so `Language.cpp` installs `EnglishPlurals` when the
  application object is made (first, so every language file is asked before it): "(s)" and "(es)" go for 1 and become "s"
  and "es" otherwise, "dictionar(y|ies)" the same. Irregular words are written with that form, not "(s)".
- Two numbers in one sentence (a count and a size, "%1 of %2 words"): only the one the unit follows goes into `%n`; the other
  is `%1`. A target that may be negative (a cutting target) cannot be `%n` (a negative `n` means "no plural"): the sentence
  has the unit word inside it, one text per unit ("%1 of %2 words", "%1 of %2 characters").
- A sentence is never put together from pieces: no "and"/"them"/"it" as separate texts. A list is
  `QLocale().createSeparatedList(...)`; a verb that agrees with the count (is/are) is two texts, or the sentence is
  written so that it needs none.
- The menu audit (`tests/m13_tests.cpp`) checks the Alt letters of the English source texts: `fixMnemonics` keeps the
  source text of an entry it moved in the properties `qbMnemonicFrom` / `qbMnemonicFixed`.

## 0.99.0: Read Aloud (item 114)

`core/ReadAloud.*` (no windows): `Settings`/`Config` (group `readaloud`, per device), the model choice, the voices, the sentence
splitter and `Session`; `ui/ReadAloudController.*` (the toolbar and the Voice menu), `ui/ReadAloudPage.*` (File > Options > Read
Aloud), `ui/MainWindowReadAloud.cpp` (the switch and the bar in the first row after Tools).

- **The order of the models is one table**: `kModelOrder` in `core/ReadAloud.cpp` (since 0.100.0 one entry, Qwen3-TTS 1.7B Q8;
  the table stays so that a second engine can be added). The default is the first that is installed, fits and (when measured) reaches real time.
- **Sound**: through the AI engine, not the Media Playback add-on (the program has no Qt Multimedia). `Output` (core) is
  implemented by `EngineOutput` over the version 2 table's `output_*` functions (`src/tools/QbAi.h`, `engines/qbai/output.cpp`:
  miniaudio's device part, f32 mono, a mutex-guarded queue read by the device callback, silence while paused or empty, `played`
  counts the frames the callback took). miniaudio.h is vendored in `engines/qbai/third_party/miniaudio` (v0.11.26, README with
  its origin; libmtmd's copy has hidden symbols and cannot be reused); backends load at run time, so no link dependency. The
  program holds the version 1 table: the output code asks `Engine::apiFor(2)`. Without a sound device miniaudio falls back to its
  silent "null" backend (so v0990h's real-engine check passes in a container); `open` fails with "no sound output ..." when even
  that fails. The fake engine counts frames (`qbai_fake_out_stats`, `qbai_fake_out_set_scale` for a faster clock). The real device
  was not heard (no sound hardware in the build environment).
- **Qwen's voices** (changed in 0.99.0, see runtime-and-addons.md "The designed voices"): reference clips `<models>/read-aloud-voices/<lang>/<voice>-<style>.wav` + `.txt`
  (`qwenClipFile(language, voice, style)`; the flat `<voice>-<style>.wav` of the first trial builds is the fallback); until a pack is
  installed the voice and style are greyed "Voice not installed yet.".
- **Pitfalls**: `Model::load` asks the main thread (ModelMemory), so nothing may wait for the worker on the main thread (the
  destructor keeps processing events); the worker may make sentences up to `ahead` past the playing one, and when all written
  sentences are played it counts as the next (else a reading that fell behind never goes on); the sound's clock and the
  sentences' lengths differ by rounding, so a sentence counts as played 30 ms before its end. The speed test result is kept per
  model and device (`readaloud/rtf/...`). The program's language for "Automatic language" is `QLocale().name()`.
- The editor marks the sentence by an extra selection (`TextEditor::setReadingRange`, joined to the search marks).

## 0.99.0: Alt letters (AU-03)

A hidden menu bar has no mnemonics, and a text field types an Alt letter that no shortcut took (shortcuts are tried before the key
reaches the field, so a key that arrives is unused). `MainWindow::eventFilter` (on the application, `MainWindowSmall.cpp`) holds
back an Alt+letter that carries its own letter in the text (AltGr characters, which differ from the key, pass; so does a key with
the group switch), opens the menu bar menu with that mnemonic at the round button in the small interface (`openSmallMenu`), and
opens the button's menu on a plain Alt (press and release, no other key or mouse button in between). Ctrl+Alt+S is the small
interface's shortcut. Mind map: each "With Arrow" entry has its own text, so each has its own letter.

## 0.99.0: small interface (item 122)

- `MainWindowSmall.cpp` (`MainWindow::setSmallInterface`), the rules and the panel in `ui/SmallInterface.*`. The mode is a
  program setting (`window/smallInterface`, written by `setSmallInterface` and by `saveWindowSettings`, read at the start and by
  `reloadFromProfile`), so a profile holds it with no code of its own (`Profiles::ownsKey` takes every key but the excluded
  ones). Android keeps `window/smallInterfaceChoice` ("full", "small", "auto") instead; `smallui::resolve(choice, physical
  pixels)` is the rule (the longer side below 1920 or the shorter below 1080), `MainWindow::applySmallRule(size)` applies it
  and is called with the real screen at the start and at a change of the choice (the tests call it with sizes).
- Nothing of the full interface is thrown away while the mode runs: the bars are only hidden (`applyBarVisibility` hides them
  and returns while `m_small`), the menu bar is hidden, the binder and the inspector are moved into the two `SlidePanel`s (the
  panel's holder takes them with `setContent`: a widget that the window put back into its splitter since is taken again, a
  pitfall found by the second switch on) and come back through `arrangePanes()`. `arrangePanes`, `applyPaneSizes`,
  `capturePaneSizes`, `updatePaneRow` and `fitPanesToScreen` do nothing while `m_small`, so the sizes of the full interface
  (`m_wideSizes`, the upright shares) stay as they were; `paneSizes()` does not read the splitter then. The switches Show
  Binder and Show Inspector are disabled meanwhile and put back to the values they had (`m_smallBinderChecked` ...); a profile
  switch updates those values first.
- The round bar is a plain `QToolBar` (`smallBar`) that is in the window's layout only while the mode runs (`placeSmallBar`
  adds it to the bottom or the right edge by the window's shape and takes it out again with `removeToolBar`), so the window's
  saved state never knows it. Buttons: `QToolButton`s with the action as default action (new, bold, italic, binder, notes,
  record) or a menu (the style menu and the label and icon menus of the Documents menu are the existing `QMenu`s; the menu
  button lists `menuBar()->actions()` menus, filled when it opens). Size: the larger of 9 mm at the screen's physical DPI
  (divided by the pixel ratio) and the toolbar icon size plus 14, at most a sixth of the window's short side; the look is a
  style sheet of palette() colors, so the theme and `:focus` (a 3 px line) follow.
- Record only: the speech add-on got the command `speech-transcription.record-only` (starts or stops a recording that never
  loads a model, whatever "When the microphone starts" says). The main window makes `tool:speech-transcription.record-only`
  for it like for every command; the button follows its presence (grayed with the reason when the add-on is missing or has no
  such command) and the checked state of `tool:speech-transcription.record`.
- The focus line is a layer that follows its target by Move and Resize events of the target only; a panel that slides moves its
  children without such events, so `SlidePanel::settled` makes the window call `FocusLine::refresh()`.
- Keys not to forget: the other View items that change panes or bars (Layout, Toolbars) are disabled while the mode runs;
  commands that show the inspector by themselves (a click on a comment mark) act on the hidden inspector in the closed panel
  (`m_inspector->show()` has no effect there) and are not redirected to the notes panel.
## Handwriting recognizer (0.99.0, item 112, part 2)

- Files: `src/ui/handwriting/OnnxRecognizer.*` (the session, the input, the registry, the install part) and `WordLayer.*` (codec, greedy
  CTC, word lists, the word layer; no ONNX Runtime and no widgets, so the checks feed it frames of their own). `installOnnxRecognizer()`
  (called by `MainWindow`) sets `Recognizer::current()` (only when none is set) and `Recognizer::setInstaller()`.
- **ONNX Runtime**: `QLibrary(ai::onnxRuntimeLibrary())`, `OrtGetApiBase`, then `GetApi(v)` for the header's version down to 16 (the
  structure only grows). The header and its two includes are in `src/third_party/onnxruntime/` (MIT, README.txt) because the pack's
  header is only there after `tools/get-onnxruntime.sh`. The library is opened once and never closed. CPU provider only; arena and
  memory pattern off (every line has its own width). Input name and output name are asked of the session.
- **Input**: the line picture on white, gray, scaled to height 96 (Qt's smooth scaling, not Lanczos), 16 px white left and right,
  white on the right up to a multiple of 8, three equal planes, value = 1 - pixel / 255. Output (1, 1623, 1, T), log-softmax per step
  (a step is 8 px of the input), blank 0, greedy; the codec JSON maps a label to a text (NFD, combining marks kept); NFC after decoding.
  A word's box comes from its first and last step: `x = (8 t - 16) / scale`.
- **Which strokes are one line** is the surface's rule (`InkCanvas::addStroke`): the same ruled row of the grid, or, without rows, a
  stroke whose middle lies within 0.4 line heights of the line's box so far.
- **Word layer** (constants at the top of `WordLayer.cpp`): a word is split at the model's spaces; punctuation around the letters stays;
  words with digits or fewer than two letters are left as read. Candidates: list words whose folded form is within
  `allowedDistance(length)` (1 to 3 letters 1, to 5 2, to 8 3, more 4), at most 300 (nearest, then most frequent). Score = CTC forward
  (natural log) over the word's steps (from the middle of the gap before to the middle of the gap after) divided by 1.5, plus 0.5 times the
  Zipf value of the list; the raw reading competes with Zipf 1 (not when it is listed itself). Letters count in either case (the case of
  the raw reading is applied to the choice: capital, all capitals); every combining mark counts as one group (`Token::mark`), which
  includes the umlaut (a helper's choice: a superset of "all accents count as an umlaut"). Split: tried only when the best single
  reading is the raw one; at every letter, both parts at least two letters and each best reading listed; the sum minus a penalty of 5
  must beat the raw score. Two languages: `readBest` keeps the larger total (the main language wins a tie). The total is the sum of the
  words' best scores, so a language whose list fits more words wins.
- **Memory**: `recognize()` asks `ModelMemory::requestLoad` on the main thread (it may unload other models), the worker loads the session
  and the word lists under the mutex and posts `modelLoaded` / `modelUsed` / `cancelLoad` back (a queued call: the worker never waits
  for the main thread, so the destructor can wait for it). The unloader (`unloadIfIdle`) uses `tryLock`: false while a line is read.
- Not done: the model sometimes puts a space inside a word (chil dren); the layer does not join words across a space.

## 0.99.0: handwriting (item 112, part 1)

- Code: `src/ui/handwriting/` (a GLOB of qbui, so a new file needs no CMake change) and `src/ui/PenInput.*`. **`PenInput`**
  is the one object that knows the pen (in range, tip down, side button, last seen / lifted by its clock): Linux and Windows feed it
  from Qt's tablet events (`feedTablet`, the barrel button is Qt's right or middle button); Android's own code feeds `feed()`
  later. `PenInput::now()` is also the clock of the whole writing area; the checks replace it (`setClock`) and call
  `InkCanvas::advance()` themselves, so no check waits for real time (the 30 ms timer only calls `advance()`).
- **`Recognizer.h`** is the interface of the later recognizer: `Request` (strokes in the line picture's coordinates, the
  picture, the languages), `Result` (words with alternatives), `recognize(request, done)` (the callback may come later),
  `memoryId()` for `ModelMemory::requestLoad/modelLoaded`, `Recognizer::setCurrent()` and the `Installer` functions (install,
  status, remove) that File > Options > Handwriting calls from its Install button. `FakeRecognizer` returns a fixed text per line.
- **`InkCanvas`** is the one writing area: a pad (own ground and grid) in the inspector tab, or an overlay child of the main
  window (no ground, a faint tint, `setMask` of the editor area, plus the pad's rectangle and the gap between them in "both"; the
  inspector's tab row and the strip stay free, because the mask leaves them out). `HandwritingController::relayoutNow()`
  moves it (an event filter on the window, the editor area, the page and the splitter schedules it). A **pointer** (pen id -1,
  mouse -2, touches by id) has an `Action`: Writing, Select, Scroll or Ignored, decided at the press from the pen/finger rules; a
  short tap on text (not beside unread ink) places the cursor and leaves no ink; `deleteWordsUnder()` handles the scratch over text.
  `Ink.h`: `isScratchOut` (four sweeps, three times longer than wide) and `HandProtection` (plain numbers: the rest zone,
  the palm size, the edge strip), tested without widgets.
- The text of a line goes to the strip at the **start of the fade** (`textReady(..., startedMs)`), and the chips fade in with
  `WordStrip::tokenAlpha`. Nothing is inserted by itself. The held cursor (`HandwritingController::held()`) is a copy of a
  `QTextCursor`, which moves with the text; it is set by a pen/finger tap through the canvas and by the editor losing the
  keyboard (the application event filter, `FocusOut`).
- **Pin**: the canvas is made transparent for mouse events (`WA_TransparentForMouseEvents`: Qt's child lookup skips it for mouse,
  touch and tablet events) and the application event filter takes the release on a text field's viewport as the place.
  A pinned text is a ghost label with a check and a cross, a place marker is a thin red frame. The text goes back to the strip
  with `setText`.
- The button is the bar item `handwriting` (a special on the Tools bar; `QWidgetAction::setVisible` follows `buttonShown`), the
  inspector tab `handwriting` is added with `addExtraTab` and its button hidden while the mode is off
  (`Inspector::setExtraTabVisible`). The settings are per device (`QSettings` group `handwriting`, `HandwritingConfig`), not
  in `AppSettings` and not in a project; the Options page is `HandwritingPage` (a page of General's list, after AI Models), applied from `OptionsDialog::apply()`.
- Android: the defaults come from `HandwritingConfig::isAndroid()` (`forceAndroid` for the checks); the keyboard switch is the
  `#ifdef Q_OS_ANDROID` block in `HandwritingController::applyMode()` (`setAutoSipEnabled(false)`, `mobile::followKeyboard()`
  when off). Android's own palm rejection and its stylus events (feeding `PenInput`) belong to the Android part.
- Pitfalls: a test cannot set a touch's contact size, so the palm size is tested on `HandProtection` itself; the layer is a
  child of the main window, never of the splitter (a child of a QSplitter becomes a pane); the touch position is read from
  `scenePosition()`, because a synthetic event has no local position.

## 0.99.0: toolbar sizes (item 116)

- One size for every bar: `AppSettings::toolbarIconSize` (settings `toolbars/iconSize`; 16 Small, 22 Normal, 32 Large;
  `toolbars::nearestSize/sizeName/boxFontFactor` in `ToolbarConfig`). `MainWindow::applyToolbarSize()` (MainWindowBars.cpp)
  sets the icon size of all seven bars, the icon bar, Profiles and Labels and of the buttons among the controls
  (`m_barButtons`, the color buttons too), and the font of the boxes (style list, font, size, line spacing, quick search, the
  theme picker, the profile button) to the program's font times the factor (0.9 | 1.0 | 1.3). It runs at the start of
  `rebuildToolBars()` (which every settings change and every profile switch reach: `applySettings()`, the settings reloader)
  and again at its end, because the buttons are made again; `m_appliedBarSize` stops repeated work. The format bars no longer
  have 18 px of their own: a row keeps one height.
- The choices: `toolbarSizeSmall/Normal/Large` in `m_toolbarSizeMenu` (one `QActionGroup`); the menu is in View > Toolbars (after
  the bar switches, before Reset Toolbar Places) and in `fillBarsMenu()` through `menuAction()`, so that both show the same
  checked choice. Customize Toolbars' combo (`toolbarIconSize`) and File > Options > Appearance use the same three values.
- The default is `AppSettings::defaultToolbarIconSize(android)`: 22, and 32 under `Q_OS_ANDROID` (the header picks the branch;
  `v0990c` checks both values through the function).
- Customize Toolbars: the button `toolbarReset` was "Standard Set" and now says "Reset" (same behavior: no question; the
  window's Apply or OK makes it count).
## 0.99.0: menu names

- One name per command: the Appearance menus (`LookMenu.cpp`) and the toolbar buttons' menus use the command's own text; an
  alias made by `menuAlias` is only for a short name inside a submenu of its own topic (Open, Split) and starts with a capital.
  "From" and "With" are capitalized (APA title case); a command ends in "…" only when a window opens first and asks.
- `fixMnemonics` (MainWindowBars.cpp) now also gives a letter to commands without one: an action with an object name that has
  no ":" and does not start with "qb", and the menus that carry the property `qbWantsMnemonic` (Label and Status: their
  titles are the project's words). Data lists (styles `style:...`, documents, files, themes) stay without.
- Format > Style (`fillStyleMenu`) lists `stylelist::shown`; with more than ten entries it is `stylelist::addTo`'s scrolling
  list, which shows no shortcuts (the commands `style:...` stay on the window, so Ctrl+Alt+0 to 9 work as before).
- `fillItemMenu` adds Convert and Merge only when the command is enabled (it must run after `updateActions`).
- Find Command (`CommandFinder.cpp`) skips menus by object name (`goToMenu`, `openQuickRefMenu`, `historyBackMenu`,
  `historyForwardMenu`): they are filled with binder titles when they open. A new menu of that kind needs its name in the list.
- The misspelled word's menu: `lookmenu::add(menu, part, parent, before)` puts Appearance in front of the separator that
  precedes "More Commands" (the hook finds the short menu through the parent of the menu named `spellingMore`).
- Mind map Format > Note Style: the styles are the entries; Redefine and Delete ask in a small `QInputDialog` list (a
  submenu with the styles would be the fourth level). Menus go three levels deep at most (suite `v0990g`).
- `Inspector::tabName` is the short name for Navigate > Inspect; `tabToolTip` stays the tab buttons' long text.
## 0.99.0 beta: table keys, the focus line, the contrast of links (item 118)

- **Table keys** (`TextEditor::tableLeaveKey`, `TextEditorTables.cpp`, called from `keyPressEvent` right after the Tab
  handling): Qt always keeps a paragraph before and after a table, so "leaving" is a move into it; a paragraph is made
  (`insertBlock` at `lastPosition()+1` / before `firstPosition()`) only where none is there. Up/Down first try
  `movePosition` inside the same cell, so a cell of several lines is walked through before the table is left.
- **The focus line** (`FocusLine`, one child of the main window above everything, transparent for the mouse): it follows
  `QApplication::focusChanged`, finds the part by walking up from the widget with the keyboard (`partOf`: binder,
  inspector, then per editor pane copyholder, corkboard, outliner, text view) and draws 4 bars of 2 px inside the part's
  rectangle in `Role::Highlight`. Parts are moved and resized: it listens to the window's and the part's Resize/Move/Show/Hide.
  A field in a toolbar or a dialog has no part: no line.
- **Contrast** (`Theme.cpp`): `resolvedColors` ends by `fitContrast` for the links that are not the writer's own: the
  nearest color toward black or white that reaches 4.5 : 1 on all of `linkPairs()` of that link (the interface link on the
  window, lists, binder, outliner, inspector, notes, tool tips and header bar; the text link on the editor paper). The
  other papers that show links (index cards, synopsis, notes, composition mode, Combined Text, quick reference, the
  copyholder) get their own link color: `TextEditor::syncPaperProperty` tells the document its paper (`qbPaper`, the
  editor's `QPalette::Base`, on every palette change) and `SpellHighlighter` shows links with `theme::linkOn(paper)` (the
  text link moved to 4.5 : 1 on that paper; the writer's own link color is kept). `paperLinkPairs()` lists those papers for
  the tests and the note. `contrastIssues` (own colors only, links and `textPairs()`) feeds the note in Appearance.
- **Cancel in Compile** (`compile/Progress.*`, `CompileDialog.cpp`): `progress::documentDone(done, total)` is called at the
  start of each document of `Compiler::build` (not held back to 100 ms) and lets the handler run events (all, so the Cancel
  button and Esc arrive; the window is modal); `requestCancel/cancelled` is the flag, cleared when a `Scope` starts. The
  output goes to `.<name>.part-<id>.<ext>` beside the file and `safesave::copyFile` puts it in place at the end;
  `CommandExporter` starts its program in a group of its own (`setsid`) and kills the group on Cancel and on the timeout.

## 0.94.0 beta: one place per topic in the menus, Find Command, the first start's page, the application menu entry

- **Menus** (`MainWindowBars.cpp`, `createMenus`): `m_layoutMenu` is now View > Layout (`paneLayoutMenu`): the positions
  (sections "Upright window", "Wide window"), the section "Saved layouts" and Save Current Layout / Manage Layouts;
  `rebuildLayoutActions()` fills all of it (it is also called inside `createMenus`, so that the commands are in the menu
  before `commands::addFromMenuBar`). The toolbar's View and Layouts buttons use the same menu. Window has no Layouts.
  Navigate > Fonts is in Format > Font (`createFontMenu(QMenu *fontMenu)`); the link commands are in Insert; Help has
  the submenus `addonsMenu` (Add-on Manager, Install Update or Add-on, the check for updates) and `troubleMenu`. The
  actions' object names did not change (saved shortcuts, toolbars and the suites use them).
- **Find Command** (`CommandFinder.*`, action `findCommand`, no shortcut: Ctrl+Shift+P is the mind map's Page Setup):
  `collect(menuBar)` walks the menus as they are (lists filled when a menu opens are not in it), `matching()` takes the
  words of the text in any order against the label and the menu path. A disabled command (or one in a disabled menu) is
  listed grayed and `runRow` refuses it.
- **The application menu** (`AppMenuEntry.*`, namespace `appmenu`): `add(moveAppImage, tools)`, `remove()`,
  `moveToApplications()`. A move sets `$APPIMAGE` (and `QB_TEST_APPIMAGE` when it named the old file) to the new path
  with `qputenv`: everything that reads the variable later (`UpdateChecker::ownAppImage`, `Launcher::startProgram`,
  `Host::commandLine`, System Information) follows. `app/integrated` and `app/integrationDeclined` are renamed too.
  Help > Add to / Remove from Application Menu: `updateApplicationMenuAction()` on opening Help.
- **The first start** (`FirstStartDialog`, `main.cpp`): one page; `main.cpp` carries out the answers after `take()`
  (`UpdateChecker::firstStartAnswered`, `MainWindow::applyFirstStartMenuChoice`). `w.show()` waits (`windowLater`) when
  the first-start page or the welcome project is due and is done when the project is open (`QB_NO_DIALOGS` keeps the old order).

## 0.93.0 beta (2026-11-24): the save text in the first editor's footer bar, no status bar row (item 11)

- **`FooterStatus`** (`src/ui/FooterStatus.*`, no Q_OBJECT): one in each `EditorPane` (`footerStatus()`, `MainWindow::editorPane(i)`),
  only the first editor's (`m_panes[0]`) is filled. It holds the label `saveState` (the save text, or a short message
  while one is shown), the label `backupState` (the link "No backups") and the `fadingNote` labels. It lays its labels
  out by hand from its width: the whole text; a message shortened with `elidedText` and the whole message as tooltip;
  below that a "●" mark (green, yellow, red for saved, not saved yet, failed; the highlight color for a message) with the
  text as tooltip; the link becomes "!" when even that is tight. `minimumSizeHint` is 0 wide, so it never widens a footer.
- **Where it sits**: `EditorPane::placeStatus()` moves the one widget into the layout of the footer page shown (text:
  the stretch between the page label and the word count; corkboard and outliner: the left half after their buttons; picture
  and PDF: after the zoom buttons; player: the end of the controls' row; empty: alone); it runs at the end of `applyMode`
  and when playback starts or ends.
- **`MainWindow`**: `showStatusNote(text, ms)` replaces `statusBar()->showMessage` (0 ms = until `clearStatusNote()`; the
  toolbar drag's hint uses it), `statusNote()` reads it, `showFadingNote` goes to `FooterStatus::showFading`. The window
  never calls `statusBar()`, so there is no row (`findChild<QStatusBar *>()` is null); `placeBesideText` no longer
  subtracts the row. Toolbars at the bottom edge are dock areas of the window and are unaffected.
  The status bar's tests read `w.statusNote()`; the crash-safe system test too.
- No project: both labels empty and hidden. Composition mode has its own window: nothing there.

## 0.93.0 beta (2026-11-23): the panes placed by the window's shape

- **Where**: `ui/MainWindowPanes.cpp` (`MainWindow::initPaneSplitters`, `arrangePanes`, `applyPaneSizes`, `capturePaneSizes`,
  `followWindowShape`, `createPaneActions`; the state is `m_upright`, `m_wideOrder`, `m_uprightEditorFirst`,
  `m_uprightBinderLeft`, `m_wideSizes[3]`, `m_uprightEditorShare`, `m_uprightBinderShare`). `m_mainSplit` is the one splitter
  below the toolbars: three columns (horizontal) when wide, two rows (vertical) when upright; `m_sideSplit` is the row of the
  binder and the inspector (upright only; when wide it hangs hidden under the window with no children). The three panes are
  moved with `QSplitter::insertWidget` (a moved pane forgets that it was hidden: `arrangePanes` sets it again from the
  switches `showBinder` / `showInspector`; `updatePaneRow` hides the side row when both are hidden).
- **Shape**: `wantsUpright()` is height > width (a square is wide); with the on-screen keyboard showing, its height is added,
  so a tablet held upright does not turn "wide" when the keyboard takes room. `resizeEvent` queues `followWindowShape` (a
  zero timer: no re-parenting inside a resize). The wide shape's least width is 808 px (binder 100 + editor 389 + inspector
  311 + lines), so a window asked for 736 px is held at 808 until the shape has changed; the upright window's least size is 525
  x 578 (the binder 100 and the inspector 311 fit beside each other from 525 px).
- **Stretch**: the editor's row has stretch 1 and the side row 0 (a shorter window, as with the keyboard, takes the height from
  the editor's row only). Sizes are set in pixels of the splitter's present size (weights that do not add up to it gave
  wrong rows).
- **Kept**: per device, in `QSettings` (never in the project): `window/paneOrder` ("BEI" ...), `window/uprightEditorFirst`,
  `window/uprightBinderLeft`, `window/uprightShares` (editor row of the height, binder of the side row), and `window/mainSplit`
  (now by pane: binder, editor, inspector; before by place, the start order is the same). Sizes are taken over (`capturePaneSizes`)
  when the writer moves a line (`splitterMoved`), when a choice changes and at closing; not at every resize, so that a
  window made narrow does not change what the wide shape remembers. A size set by code does not count unless it calls
  `capturePaneSizes` (tests move a line with the mouse events: `QSplitter::moveSplitter` is protected).
- **Named layouts** (`captureLayout` / `applyLayout`) keep their shares of the wide shape by pane (`paneSizes()`); applied in an
  upright window they are stored for the wide shape. They carry no order.
- **Menu**: View > Layout (`paneLayoutMenu`, actions `layoutEditorMiddle`, `layoutEditorBottom`, `layoutBinderLeft`,
  `layoutBinderRight`, `layoutOrder<BEI...>`, `layoutReset`), radio groups, always enabled. Test: `tests/v0930d_tests.cpp`.
## 0.93.0 beta: documents that are not shown are unloaded (item 39)

- **Where the memory went** (measured with `qb_v0930f_tests`, `QB_MEASURE=1`, `QB_MEASURE_DOCS=<n>`: a generated project of 500
  documents of 1,000 words, shown one after another through the binder; `mallinfo2` for the heap in use, `VmRSS` for the
  process): before, 168 kB of heap per document shown (the 500 documents: 16 MB when opened, 100 MB at the end, RSS 104 to
  156 MB); of it about 61 kB is the `QTextDocument` itself (read with `DocumentStore::text` only, no editor) and about
  107 kB the layout of the editor that showed it (and the spell check's block data). Nothing gave it back: `DocumentStore`
  kept every `Entry` until the project closed. After: 24.7 MB heap in use at the end (16.4 MB at the opening), RSS 106 MB,
  8 to 30 documents held at a time.
- **What is unloaded** (`DocumentStore::unloadUnused`): the whole `QTextDocument` (layout, spell check data, text) of a
  text or notes document that is not shown, has no unsaved change, and has no undo or redo step. The entry is erased
  (`aboutToDeleteDocument` first, as `forgetDocument` does; the editors let go of it), the plain-text cache for its key
  is dropped, and the next `text()` / `notes()` reads the file again (cursor places are in `ViewMemory`, by document id,
  not in the document). The `kKeepLoaded` (8) documents used last stay, so that jumping back and forth costs nothing.
  Kept always: shown ones, one with an undo or redo step, one that is read-only for its file (`m_unreadable`,
  `m_damaged`, `m_shown`, `m_missing`). A document that is only marked as changed by showing it (0.64.1) is compared with
  the bytes it was read from (`sameAsRead`, at most 40 per run, the timer comes again in 300 ms); a really changed one stays
  until it is saved.
- **The undo history** is the document's own (`QTextDocument`'s stack, `UndoNames` hangs on it), so a document with steps is
  not unloaded: its layout stays too (the stack cannot be kept without the document, and the layout cannot be freed from
  outside Qt's own classes). Every document the writer has edited in the session therefore stays until the project
  closes; documents only read or shown are the many ones in a large project, and they go.
- **Who says what is shown**: `DocumentStore::setShownProbe`, set by `MainWindow::adoptProject`: every `QTextEdit` and
  `QPlainTextEdit` of the program (the editors of any pane, Combined Text, quick references, the inspector's notes and
  snapshots), the sources of every `DocMirror` (the inspector's bookmark preview); false while a modal window is open.
  Without a probe (tests without a window, a project the window does not own) nothing is unloaded. **Android does
  unload**: `src/main.cpp` builds `qb::MainWindow` there too and `adoptProject` sets the probe without an `#ifdef` (this note
  said the opposite until the review). The Android run has to check: a project of some hundred documents browsed one
  after another holds a bounded number (`loadedCount`), text typed on the tablet and not yet saved is kept, a document
  shown again is as it was, and the on-screen keyboard's composing text is not lost when the document is shown again.
  The timer (1.5 s, from a document read while more than 8 are held) is in the store; it comes again after 3 s when a
  window is open, a job holds documents, or a nested event loop runs (`loopLevel() > 1`: a menu, a drag, a native
  dialog the probe cannot see), and once after each save (`Project::saved`, `armUnloading`), which clears the marks of
  documents that were only shown.
- **Review of 0.93.0 (the analyst's six points)**: (1) the timer comes again after a refusal (above); (2) a document found
  really changed (`sameAsRead`) is not compared again until it changes (`Entry::changes`, `comparedAt`), the compares of one
  run take about 15 ms (`QElapsedTimer`), and the timer comes again only when some were left (`comparesDone()` counts them
  for the tests); (3) `textEdited` is emitted only when `doc->isModified()` (the spell check's first pass on a document read
  anew fires `contentsChanged` without a change), and `snapshots::sameAsNewest` keeps the snapshot "Saved" from copying the
  newest snapshot; (4) Android (above); (5) on unloading, `{read, rtf, stamp}` are kept in `m_kept` (documents whose file
  is larger than `kKeptMax`, 512 kB, are not unloaded at all); when the file cannot be opened or is cut short at the next
  `readFile` and its stamp is still the kept one, the kept bytes are the text, else the file is read as before (0.64,
  0.92: unreadable, shown empty and read-only). The test switch `QB_TEST_READ_FAILS=<part of a path>` makes such a file
  unopenable (a root user ignores permissions); (6) a nested event loop refuses the run, and the entry is removed by its
  key after `aboutToDeleteDocument`.
- **`DocumentStore::Hold`**: a job that keeps documents in hand and runs the event loop (progress windows with
  `processEvents`: Compile, Replace in Project, Convert Quotes, the style and script updates, the import) creates one;
  nothing is unloaded while one lives. A new such job needs one.
- Also fixed on the way: `m_plainCache` for a notes key was not emptied when the notes were edited (a notes text
  unloaded, read again and changed would have shown the older plain text); the key is emptied at every change now.
- Not unloaded: documents with undo steps (above). The plain-text cache (`m_plainCache`, the text of every document
  asked for by search or counts, about 16 kB per 1,000 words) is bounded since 0.93.1 (to-do item 45):
  `DocumentStore::kPlainCacheBudget` characters (4,000,000, about 8 MB); past it a plain text is read from its file and
  not kept. The first texts asked for stay (no eviction): a search that walks every document of a project larger than
  the bound would otherwise throw out each kept text before it is asked for again. A changed text drops its entry
  (`dropPlain`), which frees its room.

## 0.93.0 beta: notes start as plain text (item 24)

- A notes document (`DocumentStore::load(id, true)`, also `projectNotes()`) is **plain** when it is new or empty, or when
  its file carries the mark: document property `display::kPlainNotesProp` ("qbPlainNotes"). `display::applyPlainNotes` sets the
  interface font (`plainNotesFont`, at the notes' zoom), an empty default paragraph and (Markdown) flattens the normal
  paragraphs. `setNotesZoom` and `applyFormatting` keep plain notes in that font and do not normalize them.
- **The mark in the file**: RTF `{\*\qbplainnotes}` after the header (an ignorable group), Markdown a first line
  `<!--qb-plain-notes-->`; `readFile` and `deserialize` take it off and set the property, `serialize` puts it back, so the
  checks that compare bytes (`unchangedSinceRead`) agree. Notes with text and no mark are read as before (project look).
- `TextEditor::plainNotes()`: Enter on an empty list item gives a plain paragraph; `insertFromMimeData` inserts text only
  (no formatting) unless `m_pasteKeepAll` (Edit > Paste with Formatting, the existing `pasteKeep` command).
- Suite `notesplain`.

## 0.93.0 beta (2026-11-23): the overview of the mind map

- **`ui/MindMapOverview.*`**: a child of the board view's **viewport** (so it takes mouse events and the wheel itself;
  the wheel is ignored so that it travels on to the view as over the board, `zoom::markOwn` of the view applies).
  `MindMapView` owns it (`overview()`), follows it from the scroll bars, `zoomChanged`, `resizeEvent`, the scene's
  `changed` and `boardChanged` (`refresh()`: place, size, shown or not, repaint). Not a scene item, so
  `MindMapScene::render` (PNG/PDF export, print) never holds it.
- **The map**: the area is `contentRect()` united with `visibleRect()` (the frame stays inside when the view is moved
  past the content); scale and origin come from it (`map()`). Painted from the board and `liveRect(id)` (shapes, lines,
  notes; text only when the font would be 5.5 px or more, else the colored frame). While a drag runs the map is frozen
  (`m_frozen`), or the area would change under the pointer. A click centers (`centerOn`), a press inside the frame
  keeps the grab offset. A locked board moves too: only the view changes; the scroll bars feed `setViewMemory`'s timer.
- **Shown or not** (`wantedShown`): "always" (setting) -> shown; else shown when `visibleRect()` does not hold
  `contentRect()`, hidden only when it holds it with a margin of 10 scene units (Zoom to Fit leaves 30), in between the last answer stays (no flicker).
- **Settings** (`overview::` in the same files, plain `QSettings`, per device, not in the project): `mindMap/overviewAlways`
  (bool), `mindMap/overviewSize/<kind>` (QSize; kind = the view memory's "inspector" or "window"). `overview::hub()`
  signals `modeChanged` to every view and to every controller's command. `sizeFor` is the size rule (a fifth of the
  width, at least 80 px wide, at most half the view); the overview's own size is `fittedSize`: the writer's width, the height from the area's proportions (at most half the view, the width shrinks with it); the stored height is not used; the grip is 22 px, 40 px with a touch screen or on Android.
- **The command** `mm_overview` (checkable, checked = always; its tool tip is "Overview: automatic" or "Overview: always
  shown", set in `updateActions`) is in `fillViewMenu` (the large window's View menu and the inspector's Menu > View) and is
  the default action of the bar's button `mmOverviewButton`, right after `mmMenuButton`. Icon `qb-mm-overview` (made by
  `tools/make-item-icons.py`).
- **The "Fixed:" text** (`mmFixedTitle`) is an `ElidedLabel` inside the bar (after the overview button, before the
  stretch), shortened to its room with "..." (full title in the tool tip); no row under the bar any more.
- Suite `mmoverview` (`tests/mmoverview_tests.cpp`).

## 0.92.0 beta (2026-11-20): the marks of a binder row, the fixed mind map, the shown lock

- **Row marks** (`ui/RowMarks.*`): the pin and the padlock are painted (no picture files), left of the label dot:
  `rowmarks::lockRect`, `pinRect` (the same functions for painting, clicks and tool tips; `BinderTree::pinRectOf`,
  `lockRectOf` for the tests). The tree tracks the mouse (`setMouseTracking`, `m_hover`); a press on a pin is
  swallowed (`m_pinPressed`: no selection, no drag) and emits `mindMapPinClicked`. Tool tips in `viewportEvent`.
- **The fixed mind map**: the main window keeps `m_fixedMindMapId` (`fixMindMap`, `releaseMindMap`,
  `applyFixedMindMap`), in the project's view state (`uiState["fixedMindMap"]`, per computer, so the project file
  is not touched). `Inspector::setFixedMindMapId` makes `refreshMindMap` show that item's board and
  `updateTabDots` mark its state; `MindMapPanel::setFixed` shows the line and the pressed button (the bar is built
  anew with every board, `applyFixed` sets it again). `BinderPanel::setFixedMindMap` shows the bar above the
  footer. Released in `applyFixedMindMap` when the item is gone or in the Trash (the model's rows signals queue it).
  Commands `fixMindMap`, `releaseMindMap` (Navigate > Inspect), enabled by `updateMindMapActions`.
- **The shown lock** (`core/WorkMarks.*`, `MainWindowSync.cpp`): one file per device beside each lock file,
  `<lock>-work-<machine key>.json` (`device`, `key`, `opened`, `alive`, `docs`). Written a few seconds after the
  list changed (`noteWorkChange`, `m_workDebounce`; the list: the documents changed since opening and each pane's
  current document), never for the same list; removed in `releaseLocks`; left out of backups (`Zip.cpp`). Its sign
  of life is the lock's while that device holds the lock; a device that lost the lock (`m_lockLost`) renews the file
  itself every `renewIntervalMs`. `workmarks::others` drops lists older than `staleAfterSeconds`. Read every 30 s
  (`m_workPoll`; `QB_WORK_MARKS_MS` in test builds), which writes nothing.

## Toolbars rearranged freely (0.91.1 beta, 2026-11-13)

Reported on 0.91.0 (Kubuntu, Wayland): no order change, no way from one row into the other (nothing
moved), and a row was stuck with Search pulled to the far right. This section replaces what the 0.91.0 section
below says about the drag, the gaps and `window/state`.

- **Causes.** (1) 0.91.0 had no change of order at all. (2) A way into another row was Qt's own toolbar drag, and on
  Wayland Qt runs it as a desktop drag and drop (`QMainWindowLayout::needsPlatformDrag`, `QDrag::exec` in
  `performPlatformWidgetDrag`); on the writer's desktop nothing moved (which step fails there: not known, no Wayland
  in the workspace). (3) Stuck: `moveBarSideways` took room only from the row's last bar (`last->width() -
  sizeHint`), never from the gap after the dragged bar; with Search at the far right no bar before it could move.
- **`ui/BarPlaces.*`** (no widgets, the rules): `Places` = rows of `Slot{name, lead}` at the top and bottom edge, as
  they show from the top down; `lead` = free space in front of a bar (none for a row's first). `toText`/`fromText`
  (one line per row, `top|mainToolbar:0 themesBar:0 searchBar:120`), `normalized` (every bar once, unknown dropped,
  a missing bar behind its standard neighbor, no empty row), `moved` (a bar to a `Target`: row + `before`, or a new
  row; the bars after its old place close up, its lead goes to the next bar that shows, it arrives with lead 0),
  `fitted` (leads shrink in proportion in a row that is too narrow), `shifted` (a bar along its row: left to the end
  of the bar before it, right until the bars after it stand together at the row's end; the others keep their places
  until it reaches them).
- **`ui/BarDock.*`** (a child of the window, `findChild<BarDock *>()`): keeps the places in **`window/barRows`**
  (`load` at the start after `restoreState`; without the key, after 0.91.0: `placesOfWindow()` + `window/barGaps`),
  `arrange()` adds every bar anew in the places' order (`addToolBar` moves a bar that is already there without hiding
  it; a break between rows; the bottom edge's rows from the window's edge upward, as Qt counts them), `refit()` shows
  the leads as gaps (`GripBar::setGap` of the bar on the left) and runs after a resize, a bar's show or hide and a
  layout request. It still writes `window/barGaps` for 0.91.0. `placesOfWindow()` reads the rows from the window's
  layout (`layout()->itemAt`, `toolBarArea`, `toolBarBreak`); the tests compare it with `places()` and with what shows.
- **The drag** (`pressed`/`movedTo`/`released` from `GripBar`'s signals): `GripBar::event` keeps every press, move and
  release on the grip to itself, so **Qt's toolbar drag can never start** (do not hand events on the grip back to
  `QToolBar`). Positions are the bar's own, mapped to the window: no screen coordinates, no window of its own, no
  mouse grab. Two modes, decided per mouse move from the row's geometry as the drag began (`Drag::bands`):
  **Shift** (the mouse in the bar's own row, between the middles of its neighbors, or still pushing the next bar
  ahead): the gaps change at once; **Place** (past a neighbor's middle, another row, the strip of `kZone` px under
  the top rows or over the bottom edge, the status bar): nothing changes while the button is down, the marker
  (`barMarker`, a 3 px line in the highlight color) shows the place, `moved()` + `arrange()` at the release. A place
  that changes nothing is none (forbidden pointer). Esc (application event filter while a drag runs), the window's
  deactivation or the bar's hiding end a drag without a change. The first mode needs the gaps of the row as it shows
  (read from the bars' positions at the drag's start); at its end those are what the places keep.
- `MainWindow`: `m_barDock` is made after `restoreState` (the icon bar exists by then); `resetToolbarPlaces` =
  `BarDock::reset`. `placeToolBars()` is only the first placing and the one-time step for states older than 0.91.0.
  `moveBarSideways`, `saveBarGaps`, `loadBarGaps` are gone. The rows' switches still go by the bar, not by the row
  it stands in.
- Tests: `qb_v0911_tests` (the rules; Qt's drag out of the game; the stuck row; order; rows; a new row; the bottom
  edge; Esc; a drop on nothing; kept and found again; the step from 0.91.0; Reset; a hidden bar; a narrow window; 60
  random drags, then every bar still movable). With the room rule of 0.91.0 put back into `shifted`, the checks named
  "THE REPORT" fail (tried in this job). `qb_v0910_tests`: its drag checks follow the new drag.
- Test drags: tell every mouse step from the window's coordinates (`bar->mapFrom(&w, p)`), as the bar may move. A
  drag far to the left or right of a neighbor's middle is a change of order now, not a shift.
- Not checked here: the drag on Wayland (the workspace has X11 only); a real mouse release outside the window; the
  Windows machine (a new suite goes into `EXPLORE` of `win-tests.sh` first; not done in this job, PR #65 touches
  that file).

## Backups in one folder, eight toolbars, theme buttons (0.91.0 beta, 2026-11-13)

Three requests of the writer in one job (a new AppImage; Linux published as `v0.91.0-beta`, Windows built afterwards
as an experimental test build).

- **Backups straight in the backup folder** (`core/Backup.*`; a backup folder is chosen so that
  all the backups go in there). `Where::BackupFolder` (was `ProjectFolder`) writes into the folder itself; a project's
  backups are the files in the program's own name form whose title part (`ownTitle`: what stands before the last
  " bak <date time>") equals `text::safeFileName(p->title())` (`ownBackupsOf`): only they count for `keep` and can be
  deleted. Compared as text, never as a file pattern (a title may hold `[ ] ? *`). Two projects with the same title
  share backups and `keep` (the writer's choice, as before 0.70.0); after a title change the old title's backups stay.
  `backupsFor(p, dir)` (Restore From Backup) also lists other files that begin "<title> bak " (sync copies).
  The folder per project of 0.70.0 to 0.90.4 is `formerProjectFolder` ("" when there is none): never written, counted
  or cleaned any more, its backups listed by `formerBackupsFor` and shown by Restore with " (in the folder ...)".
  Backups that waited for it (work folder of `<dir>/<title> <key>`) are put into the backup folder by the next backup,
  and that work folder goes. One work folder now serves every project of a backup folder: of the waiting backups only
  those of this title are trimmed to `keep`. Show Backup Folder opens the backup folder. Do not bring the folder per
  project back without the writer's word.
- **Seven toolbars and the icon bar** (`ui/ToolbarConfig.*`, `MainWindowBars.cpp`): `toolbars::Bar` = Main, Format
  (style and font; both keep their numbers and the object names "mainToolbar", "formatBar"), Themes, Search, Tools,
  Character, Paragraph (`allBars()` gives the window's order; `barKey`, `barName`, `barObjectName`, `barCommand`).
  `MainWindow::m_bars[]`; each a `GripBar` (`ui/GripBar.*`), `setMovable(true)`, not floatable, top and bottom edge
  only. **The grip**: `GripBar` paints two columns of dots over the style's handle (`gripRect()` =
  `SE_ToolBarHandle`) and shows the move pointer there. Dragged out of its row, Qt unplugs the bar and puts it into
  another row or at the other edge (rows and edges are in `window/state`, `saveState`). Dragged along its row, Qt would
  move the border between the bar and the one before it: the dragged bar shrinks and its buttons go into the overflow
  menu while the bars after it stay (seen in this job's first screenshots). So `GripBar::event` keeps the sideways
  moves to itself (it returns true for them and hands the events to Qt only once the mouse has left the row), and
  `MainWindow::moveBarSideways` changes the **gap** of the bar before it in the row (`GripBar::setGap`: a spacer after
  the last button, on the bar only while there is a gap; `window/barGaps`, read by `loadBarGaps`). The bars after it
  move along, the row's last bar (which Qt stretches to the edge) gives the room, and a bar goes right only as far as
  that room. This is what the writer called adjustable separators. Qt's own `moveToolBar` must stay unused: it sets
  preferred sizes that would fight the gaps. Tests drag with mouse events told from screen positions (the bar moves
  under the mouse between two events). `placeToolBars()` = the
  standard places (two rows), run once after an older state was restored (`window/barPlaces0910`) and by the command
  `resetToolbarPlaces` (which also closes every gap). **Two levels of switches**: `showToolbar` and `showFormatBar` switch a row's bars as before
  (layouts, Composition Mode and their tests rely on them); each bar has a command `showBar<Key>` kept in
  `AppSettings::toolbarHidden`; `applyBarVisibility()` shows a bar when both are on and disables a bar's switch while
  its row is off. Never call `setVisible` on one of the seven bars elsewhere. `createPopupMenu()` is overridden
  (Qt's own menu would switch bars past the switches); `fillBarsMenu` fills it and the bars' right-click menus.
  Lists: `AppSettings::toolbarList(bar)` (members `toolbarMain`, `toolbarFormat`, `toolbarThemes` ...), settings keys
  `toolbars/bar-<key>`, `toolbars/hidden`. The keys `toolbars/main` and `toolbars/format` of earlier versions are read
  once (`toolbars/split0910`), split by `toolbars::splitFormer` (an item goes to the bar that has it in the standard
  sets, an unknown one with the item before it, spaces dropped; a bar that gets nothing from an arranged list is
  switched off) and never written again, so an older version started afterwards finds its toolbars. The one-time
  additions of 0.60.4 and 0.90.2 run inside that step. An empty list means the standard set, so a bar left empty in
  Customize Toolbars is switched off instead. Controls (`specials`) belong to the main toolbars or to the format
  toolbars and exist once: `ToolbarDialog::addItem` moves one from the bar that has it. Tool buttons of writing tools
  stand on the Tools bar (`placeToolButtonsOnce` on `toolbarTools`). A new bar needs: the enum, `allBars`, the names,
  a standard set, a member in `AppSettings`, the menu line in `createMenus`, a German name.
- **Theme buttons** (`ui/ThemePicker.*`): Bright and Dark show the theme assigned to them (`window/themeBright`,
  `window/themeDark`; "light" and "dark" at first; right-click assigns), U1 and U2 are the own themes `user:User_1` and
  `user:User_2` (`store`: `theme::currentLook()` saved under that id). `press` shows a theme as it is
  (`themeui::useAsItIs`), after `keepOwnLook`: own colors and fonts on top (`themeui::ownChanges() > 0`) go into an
  empty U button without a question, else the writer is asked (Save in U1, Save in U2, Switch Without Saving, Cancel;
  `setAnswerForTests`). The list holds every theme and still runs `themeui::choose`. A fresh program has two own
  colors (the standard paper, `standardOwnColors`), so the first click on Bright or Dark fills U1. The filter of
  0.90.2 (`window/themeFilter`) is not read any more.
- Tests: `qb_v0910_tests` (backups: what waited for a project's folder, titles with special characters; toolbars:
  standard places, contents, a bar dragged along the row by its grip with mouse events (the bars after it make room,
  the row's end is the limit, back to the left), the bottom edge, the window state, Reset, the switches, the popup
  menu, Customize Toolbars); the theme buttons and the split of an arranged main
  toolbar are in `qb_v0902_tests`; changed for the new behavior: v0700 and v0810 (backups by title), v0903, v021, ui,
  v061, v0601, v0604, v017.
- Not checked here: dragging a toolbar on Wayland (the checks run on X11). The Windows machine (run of 1614366, the
  first of the branch `win/0.91.0`, 48 min): no compiler error, program 26, setup 11, layout 8 checks ok, 34 suites
  with 0 failures; v0910 passed at its first run there (32 checks, the drags included) and is counted since.

## The writer's list after 0.90.1 (0.90.2 beta, 2026-11-13)

- **No P/A badges**: `optstore::mark` keeps only the key and the base tool tip (no badge, no "storageHolder");
  `refresh` sets the tool tip and the control's property `qbPlace` ("P"/"A"). The explanation sentences lost their
  "(A)"/"(P)". The holders had spread a fixed-width color button's free space (QPushButton keeps its GrowFlag after
  `setFixedWidth`), so the Mind Map page's color buttons stood at the far right.
- **`theme::Role::Invisibles`** ("invisibles", `Area::Editor`; default `mix(paper, editorText, 0.45)`, what was drawn
  before): `TextColumnView::applyColors` hands it to each editor (`TextEditor::setInvisiblesColor`; invalid for custom
  colors, i.e. composition mode: the text at 45 % as before). Listed in Appearance > Textual Marks and the editor's
  right-click Appearance menu; `v0402`'s digest leaves it out (with `inspectorFields`).
- **Appearance pages**: `LPageView` is gone; `editorPageSurround` ("Around the pages (only in page view)") is in Main
  Editor with the page-view hint. `LookPageId` must match `lookPages()`' order.
- **The theme list** (`ui/ThemePicker.*`, toolbar special `themePicker`, standard set `redo, <>, themePicker, <>,
  searchMenu`; `AppSettings::load` adds it once to an arranged main toolbar, key `toolbars/themePicker0902`):
  `QButtonGroup` of `themeFilterBright/Dark/Both` (setting `window/themeFilter`, program-only by its group), the combo
  `themeCombo` filled again in `showPopup` and on `theme::Notifier::changed`; a choice runs `themeui::choose(window(),
  id)` (as View > Themes). `theme::brightnessOf(id)`: by the resolved Window color; `followDesktop` = Either (in both
  lists). `ThemePicker::giveWay(bar, action, quickSearch)` (a filter on the main toolbar): when the quick search would go
  into the overflow menu, the list's action is hidden; shown again when the bar is `need` wider (and at every
  `rebuildToolBars`).
- **WindowCare** (a 0.90.1 bug, a rare SIGSEGV of the ui suite in `Filter::eventFilter` at a dialog's hide): the owner and
  focus widget at a dialog's Show are kept as `QPointer`s in the filter (`m_before`), no longer as `QObject*` properties
  of the dialog (`qobject_cast` on a deleted one). Guard every widget pointer that outlives an event this way.
- **Download page** (`tools/download-page.py`, `others()`): under each system's full version the program alone, the
  update and the audio and video add-ons (`media-all-formats.qbpkg`; Windows: names with "windows"); only files the
  release has. Since 2026-12-25 the sync server and the translation server (Windows, Linux) are on one card of their own, "Servers"
  (`servers_card()`); keep the id `sync-server` in it, released programs link to it (`LiveSyncPage::serverGuideUrl`). Windows'
  releases take this tool from `main`; `android/main` has a copy of its own: change both. The NAS server's Docker image has a button there,
  too (2026-12-29: nobody found the link in the folded steps); the setup guide sends people to it (`docs/nas-guide.md`, 2.5).

## Memory and the usability review (0.90.1 beta, 2026-11-13)

- **Menus filled in `aboutToShow`** are emptied with `qb::clearMenu` (`ui/MenuClear.h`): `QMenu::clear()` keeps the
  submenus made by `addMenu()` (children of the menu, their entries owned by them); heaptrack found them as about 70 % of
  the memory after the system test's writing day. Use `clearMenu` for every menu built anew when it opens.
- **Where an option is kept** (`ui/OptionStorage.*`, `optstore::mark(control, key)` in `OptionsDialogStorage.cpp`,
  `refreshStorage()` from `updateScopeInfo` and the look scope): a badge ("storageBadge", green P / blue A, property
  `qbPlace`) before each control (moved into a "storageHolder"), the tool tip's last paragraph says fixed or depending.
  Keys: the settings key ("group/key"), "group/*" for a group (zoomDefault, tools/<id>), "look" for the look. A **new
  option needs a mark** there: `qb_v0901_tests` fails on any input of File > Options without one (list of non-options
  in `notAnOption`). Tool tips set later go through `optstore::setToolTip` (keeps the place sentence).
- **`ui/WindowCare.*`** (one application event filter, `windowcare::install()` from the MainWindow constructor): dialogs
  fitted to `usableArea` at Show (`fitInto`, title bar room 34 px), the keyboard given back to the owner's former focus
  widget after a dialog hides (at 0 ms and again at 250 ms: without a window manager X takes the focus away later),
  placeholder colors at 4.5:1 (`readablePlaceholder`), `addCloseButton` for Qt's print previews.
- **Undo names** (`ui/UndoNames.*`, `MainWindowUndo.cpp`): a "book" (child object of each QTextDocument) maps Qt's raw
  undo count (`availableUndoSteps` counts single changes, an edit block several; Qt 6.12's `availableRedoSteps` is one
  short) to named steps; names come from `nameStepsOf` (every `act()` helper connects it before the command's slot),
  `TextEditor::keyPressEvent` (Typing, Delete, Paste, Cut) or the change itself. Undo/Redo act on the focus widget
  only and are disabled where nothing can be undone; the toolbar buttons "undoButton"/"redoButton" get the lists
  "undoList"/"redoList" in `placeToolButtons`. Format commands run in one edit block (one step).
- **Numbers**: `language::applyNumbers(groupDigits)` sets `QLocale::setDefault` to the locale as before (German for the
  German program, else `QLocale::system()`) with only the number options changed (`OmitGroupSeparator` when
  `app/groupDigits` is off); `text::plural` uses it. Never set en_US as the default: `units::metric()` ("as in the system
  settings") and `PageSetup::forLocale()` read the default locale's measurement system (inches and US Letter on a German
  desktop: the first release run of 0.90.1 failed in m6 and v0212 for it).
- Also: `MainWindow::showBinderBackgroundMenu` (signal `BinderPanel::backgroundMenuRequested`), `Inspector::focusSynopsis
  / focusNotes` (commands `goSynopsis` Ctrl+Alt+Y, `goNotes` Ctrl+Alt+N), Ctrl+Alt+4..9 for the first six styles of
  `stylelist::all` without a shortcut, `backupNow` Ctrl+Shift+B, `links::fileQuestion` / `breakable`, Compile's
  `fitFormatsColumn` and `window/compileSplit`. New German texts: lupdate on a copy, then the new messages put into
  `translations/quillbinder_de.ts` in its own layout (Qt 6.12's lupdate rewrites the whole file).

## Paragraph buttons of the format bar (0.60.4)

- Specials `spaceBefore`, `spaceAfter`, `indentFirst`, `indentLeft` (`toolbars::specials(Bar::Format)`, standard set after
  `numbers`): `QToolButton`s `para_<id>` with the menus `paraMenu_<id>`, filled in `MainWindow::fillParagraphMenu` (values in pt for
  spacing, `units::` for indents, the value at the cursor ticked, `paraOther` asks with `QInputDialog::getDouble`); they apply a
  `direct::ParaSpec` with one bit through `TextEditor::applyParaSpec` (selected paragraphs, one undo step). Enabled with the
  other format controls in `updateFormatBar`. Icons drawn in code (`icons::kSpaceBefore` ... , `ParagraphEngine` in
  `ItemIcons.cpp`). `AppSettings::load` adds them once to a format bar the writer arranged (key `toolbars/paraButtons0604`).

## Folder totals in binder and footers, Inspector Background (0.60.3)

- **Binder tool tip** (`BinderModel::data`, `Qt::ToolTipRole`): a container shows `totalWordCount()` and, with text of its
  own and children, "(its own text: ...)".
- **Footers**: `folderCount`, `folderCountCorkboard`, `folderCountOutliner` are `QToolButton`s; a click runs
  `EditorPane::showCountDetails(button, folderCountDetails())` (texts counted again with `text::count`; the document count
  uses the same popup, `countLines`). Corkboard and outliner footers use `centeredFooter`: two side widgets with stretch 1
  and the total between them, so it stays in the middle.
- **Colors**: `theme::Role::InspectorFields` (key `inspectorFields`, label "Inspector Background", `Area::General`, defaults
  to `base`; `NotesPaper` defaults to it). `Inspector::applyTheme` puts it into the inspector's Base / AlternateBase with
  `theme::readableOn` as Text; it does not count as a change of the window palette in `theme::apply()`. `base` is no
  longer offered (General Interface lists `inspectorFields` instead); `AppSettings::load` moves an own `base` to
  `inspectorFields`. `InspectorBackground` (the strips) is labelled "Inspector Strips". `theme::panelFields(w)` gives a
  widget Base = Window and Text = WindowText (only those roles; refreshed on `Notifier::changed`): the three main toolbars
  and the option dialog's `optionPages`, sub-page lists and `appearanceAreas`. The ruler draws the column as a frame on
  Window. `lookmenu::fill` adds `lookColor_inspectorFields` for `Part::Inspector` (writes `AppSettings::ownColors`).
  `tests/v0402_tests.cpp` leaves `inspectorFields` out of the theme digest; `tests/v0603_tests.cpp` checks it equals `base`.
- **Double-click beside the text**: `TextColumnView::besideTextDoubleClicked` -> `EditorPane::revealRequested` -> the action
  `reveal` (Reveal in Binder) for that pane; `BinderPanel::flash` blinks the row twice (widget `binderFlash` over the row,
  `flashStep`, 220 ms). A pane has a second, hidden `TextColumnView` (the copyholder): tests pick the visible one.
- **Font names that are not families** (`fontfaces::resolve / substituteUnknown`, `src/text/FontFaces.cpp`): face and
  PostScript names ("SitkaTextItalic", "Georgia-BoldItalic") are matched to an installed family (style words and "MT"/"PS"
  taken off the end, spaces and case ignored, then shorter CamelCase stems) and given to Qt as a font substitution
  (`QFont::insertSubstitution`), so the text keeps the name. Called for RTF font tables (the RTF reader also takes italic
  and bold from the name) and for `font-family` in Markdown spans; results are cached until the fonts change.

## Paste with formatting, invisibles, folder totals, styles over paragraphs (0.60.1)

- **Edit > Paste with Formatting** (`pasteKeep`, Ctrl+Alt+Shift+V): `TextEditor::pasteKeepingFormatting()` sets
  `m_pasteKeepAll` around `paste()`; `insertFromMimeData` then reads RTF with `keepFormatting` and HTML with fonts, and
  `insertSemantic(..., keepParagraphs)` gives each pasted paragraph `direct::withParaSpec(effectiveParaSpec(source))` (the
  first one only when it lands in an empty paragraph). Plain Paste is unchanged. 0.60.2: `TextEditor::contextMenuEvent` puts
  `ctx-pastePlain` (`pasteMatchingStyle()`, also behind Edit > Paste and Match Style) and `ctx-pasteKeep` right after Qt's
  `edit-paste` action, with the shortcuts of `commands::shortcutOf`.
- **Show Invisibles** (`showInvisibles`, `AppSettings::showInvisibles`, toolbar standard set, View button menu):
  `TextEditor::paintInvisibles` draws over the text from the block layouts (not in notes editors); the document's
  text option is never touched, so prints, compile and mirrors stay clean. `blockBoundingRect(b).topLeft()` is the
  layout origin (Qt moves the rect there). The toolbar icon is drawn in code (`icons::kShowInvisibles`, `PilcrowEngine`
  in `ItemIcons.cpp`): neither Breeze nor the bundled set has a pilcrow.
- **Folder totals**: `BinderItem::totalWordCount / totalCharCount`; `EditorPane::folderCountText()` (labels
  `folderCount`, `folderCountCorkboard`, `folderCountOutliner`; refreshed in `updateCounts` and `refresh`), the
  inspector's `inspectorFolderCount` row (`Inspector::refreshTotal`, on `countsChanged` and settings changes). Counts
  follow edits through `DocumentStore`'s 600 ms count timer, not through saving.
- **Styles over paragraphs**: `display::applyParagraphStyle(..., StyleOver::Paragraphs)` (used by
  `TextEditor::setParagraphStyle`, i.e. every style command) clears the char spec set by hand (family, size, weight
  other than bold, color, letter spacing, capitals) before the style; bold, italic, underline, strikethrough,
  highlights and character styles stay; a selection ending at a paragraph's start leaves it out. Paste Formatting and
  script elements keep `StyleOver::KeepOwn`.

## Titles, format bar, style list, alignment (0.40.3)

- **Titles from the first line** (`src/ui/MainWindowTitles.cpp`): a text item titled "" or "Untitled" (`text::isUntitled`)
  gets `text::firstLineTitle` (first line with words, no inline notes or pictures, at most 60 characters) through
  `DocumentStore::textEdited` and a 400 ms timer; `BinderItem::autoTitle` (attribute `autoTitle` in the project file) keeps
  it following; `BinderModel::setData` (every rename by hand) clears it. `queueUntitledDocuments` at `adoptProject` names
  older "Untitled" documents that have text (by the counts kept in the project file).
- **Format bar = what is seen**: `TextEditor::barState()` (toggles, super/subscript, font, size, alignment, line spacing over
  the whole selection; empty when mixed) and `paragraphStylesMixed()`; `toggleState(true)` (by hand) is no longer what the
  bar shows. Not bold / not italic inside a bold / italic style: `props::NotBold` / `NotItalic` (set by `setBold(false)`,
  honored by `styles::applyChars`), in Markdown a span `font-weight:normal` / `font-style:normal`.
- **Alignment of the main text**: `Formatting::align` (was `bool justify`; project file and settings files write `align` and
  still `justify` for older versions; `AppSettings::newAlign`, key `newAlign` plus `newJustify`); `ui/AlignButtons.*`.
  Compile's exporter interface still has `justify` only: centered or right body text comes through the paragraphs.
- **Style list** (`src/ui/StyleList.*`): `Project::styleListOrder / styleListHidden` (element `StyleList` in the project file,
  `list` / `hidden` in the styles section of settings files), `stylelist::addTo` (plain entries up to ten, else a scrolling
  `QListWidget` in a `QWidgetAction`), `StyleCombo` (the format bar's combo box with this popup; its items hold all styles so
  it can name a hidden one), `StyleListDialog`. `MainWindow::fillStyleList` builds the popup and the right-click Style menu.
- **Styles panel**: dialogs started from it get `styleUiParent()` (the panel) as parent; No Style's Redefine From Selection is
  `MainWindow::redefineNoStyleFromSelection` (project formatting + `formatchange::followProject`, own formatting too).
- **Spelling menu**: on a misspelled word `TextEditor::contextMenuEvent` puts everything else into the submenu `spellingMore`.

## The look per project, settings files, style changes, no jump (0.40.2)

- **Look per project** (`src/ui/ProjectLook.*`, `look::`): theme, own colors and fonts of the areas (everything but
  `theme::Area::General` and the interface font), text column width and the border beside the text are stored in
  `settings/look.json` of the project. `MainWindow::adoptProject(p, isNew)` calls `look::settle` (a project without the
  file gets the look for new projects = `AppSettings`; an existing one without a border) and `look::activate`, which
  hands it to `theme::setAreaLook` before `theme::apply()`. `AppSettings::theme / ownColors / ownFonts / editorWidth /
  textBorder` are the look for **new projects** (and the program's menus and panels). Never change a built-in theme's
  colors in an update: `tests/v0402_tests.cpp` keeps a digest of them; a new look goes into a new theme or into the
  look for new projects. File > Options > Appearance has `optLookScope` (this project / new projects); View > Themes
  (`themeui::choose`) sets both.
- **Right-click "Appearance"** (`src/ui/LookMenu.*`, `lookmenu::add / popup`, parts Editor, HeaderBar, Binder,
  Corkboard, Outliner, Inspector, Composition): changes go through `look::change` (the open project's look).
- **Settings files** (`src/core/SettingsFile.*`: sections, capture by names, compare, `applyData`;
  `src/ui/SettingsTransfer.*`: the per-section window; `src/ui/MainWindowSettings.cpp`: Project > Save / Load Project
  Settings). What documents use is never dropped; the settings before loading are kept in
  `settings/settings-before-loading-<date>.qbsettings`.
- **Style changes** reach all text of the style: `direct::takeStyle` (members and paragraph bits that changed, also
  where set by hand), called from `MainWindow::commitStyles` through `formatchange::takeStyle` (snapshot first).
- **No jump on click / right-click**: `TextEditor::cursorMovedByMouse()` makes `TextColumnView::ensureCursorVisible`
  scroll only when the cursor is out of sight; non-left presses are accepted in the editor so they do not reach the
  paper's click handler; `TextColumnView::clickBesideText` puts the cursor on the line beside a click.

## Fonts with several designs, the format buttons (0.40.1)

- `src/text/FontFaces.*`: `fontfaces::install()` (called by `main.cpp` right after the application object; again
  when Qt reads its fonts anew) gives each design of a family that holds several (optical sizes such as Windows 11's
  Sitka, widths) a family of its own in Qt's font list ("Sitka Text" with only the Text faces), so that Bold and
  Italic stay within the design. It works on Qt's private `QFontDatabasePrivate` (families, foundries, styles;
  handles are `FontFile` = file + fontconfig index) and registers faces with `QPlatformFontDatabase::registerFont`.
  The faces of a variable font are read from the file's `fvar`/`name`/`OS/2` tables (read only), because Qt 6.4 files
  the font as a whole under a named face, or folds the faces of one weight into it, depending on fontconfig's order.
  The font files are never changed or copied (Windows fonts may not be modified or converted). `QB_KEEP_FONT_FAMILIES=1`
  switches it off. A new Qt version needs a look at this file (0.80.0, Qt 6.12: `registerFont` takes `colorFont`,
  taken from the family; the separation works as on 6.4, `qb_v0401_tests` passes).
- The Bold / Italic / Underline / Strikethrough buttons and commands work on the whole selection:
  `toggleStateOf` / `TextEditor::toggleState(byHand)` and `setBold` ... in `src/ui/TextEditor.*`; also
  `ObjectTextEdit::isOn` and the fonts window. `TextColumnView` refreshes the format bar on selection changes
  (only for a selection there is); `MainWindow`'s destructor disconnects its panes first.
- `tests/v0401_tests.cpp` uses the free Source Serif 4 variable font in `tests/fonts` (OFL, unchanged; through a
  fontconfig file of the test's own), which is built like Sitka.

## Parts, places, mirrored text (0.21.1)

- Zoom parts: `zoom::kInsp*` and `zoom::kObjectsSheet` in `src/ui/Zoom.*`; a part is a marked widget inside an area
  (`zoom::mark` + `attachFonts`); a root always gets its font set, so it does not take the zoomed font of an area around it;
  widgets made later in a zoomed area are scaled when Qt polishes them (`Filter::adopt`). `QB_ZOOM_DEBUG=1` traces scaling.
- `src/ui/DocMirror.*` keeps a copy of a document in step both ways (the inspector's bookmark preview); it copies changed
  spans piece by piece (not `insertFragment`, which adds paragraphs around lists), ignores Qt's "layout created"
  notifications, and rebuilds the copy only as a last resort.
- `src/ui/ViewMemory.*`: places kept in `Project::uiState` (settings/ui.json): text places per document or combined-text group
  (`TextColumnView::rememberPlace / restorePlace`), board views per board and kind (`MindMapView::setViewMemory`), picture
  and PDF zoom and page (`MediaView`), the inspector (`Inspector::saveState / restoreState`). Nothing here marks the project
  dirty; `MainWindow::saveUiState` writes them at close.
- Mind map backgrounds: `Settings::ownLight / ownDark` (file element `QuillbinderBackground`), `MindMapPrefs::boardBackground`
  / `boardBackgroundDark`, `MindMapDoc::applyBackground` works out the color shown; `BackgroundColor` stays for older readers.
- The format bar's target: `MainWindow::editor()` (TextEditor) and `objectTextTarget()` (`ObjectTextEdit`), both following
  `m_lastTextField` while the keyboard is on the format bar or in a popup.

## Options, zoom, palette (0.21)

File > Options (`src/ui/OptionsDialog.*`) builds every page from `AppSettings` (and `MindMapPrefs`, the zoom
settings) and writes everything back in `apply()`; a new option needs a field in `AppSettings` (load, save,
`resetToDefaults` covers its group), a widget with an object name `opt...`, a line in `apply()`, the code that
acts on it, and a check in `tests/v021_tests.cpp`. Settings the core libraries need are handed over in
`AppSettings::pushToModules()`. Ctrl + wheel: `src/ui/Zoom.*` (mark an area, or give it a handler). Colors offered
to the writer come from `src/ui/ColorPalette.*`. Corrections while typing: `src/text/AutoCorrect.*`.

## Objects (0.20)

The Objects sheet keeps its data in `objects/` of the project folder (one JSON file per object,
`objects/schema.json` for categories, templates, colors and folders), never in the `.qbx`, so older
versions keep working with the project; see `docs/developer-guide.md` section 11. Core: `src/core/Objects.*`
(`Project::objects()`), UI: `src/ui/ObjectsUi.*` (inspector tab `Inspector::Objects`, `ObjectsWindow`,
`ObjectTemplatesDialog`). Object links are `qbobj://<id>` (document links `qb://<id>`).
