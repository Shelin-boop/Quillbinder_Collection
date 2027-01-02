# Android

Moved out of `CLAUDE.md` on 2026-11-15 (the index there lists every file); sections newest first. Search with grep and read only the section a job needs. A job adds its notes here as a new section at the top.

## Android 0.116.0 beta: what is Android's own in the new functions (2027-01-01)

- **The world of a series** (Linux 535f01b2; how it works: `saving-and-safety.md`, the first section) came over without a line of Android's own. "Choose a Book of the Series..." and "Find It..." use `QFileDialog`, as Open Project does: every such window of the program gets the tablet's shared folders at its side and begins
  in one of them (`MobileFiles.cpp`, `FileWindows`), so the hook `seriesui::hooks().folder` stays unused. A folder the app may not read is a book that is "not on this device". The look at the other books starts when the window becomes active, which on a tablet is also so after each menu and dialog: `Exchange::soon()` looks once in
  5 s at the most, and reads only files whose time or size has changed.
- **A-W15** (`cs_hands.cpp`): a series by hand, with a finger, wide, and with a pen, upright, in German. `Round` there has what a case of this kind needs (whole on the screen and no keyboard by itself, a button by its name, words from the on-screen keyboard, a button with a menu and a line of it): the cases of the other functions of 0.116.0 use it, too.
- **The revision pass** (Linux 732daef5; how it works: `ui.md`, "0.116.0: the revision pass"). Checks of what follows: `tests/v0116a_tests.cpp` (v0116a, Android's own suite for the new functions of 0.116.0; the other parts go into it, too), on the PC build and on the emulated tablet.
  - *Two fingers moved the enlarged page twice as far.* `QAbstractScrollArea` grabs the pan gesture for its viewport by itself, and scrolls with it, beside what `RevisionPages::touch()` does. `viewport()->ungrabGesture(Qt::PanGesture)`. The same on every system with a touch screen. And the program's filter for
    the fingers made Ctrl+wheel of the same two fingers: widgets that take their touches themselves stand in `takesTouches()` (`MobileTouch.cpp`). A new widget of this kind has to be added there.
  - *Memory.* A page was kept as a picture at every zoom, up to six of them: at zoom 5 on a screen with twice the points about 2 GB. Now a page of more than 12 million points is painted straight away, and all kept ones have 36 million (144 MB) at the most.
  - *The on-screen keyboard.* `MobileRoom.cpp` moves the contents of a window so that the field with the keyboard is in sight; the small window of a mark has buttons below its field. `RevisionWindow::roomForBubble()` takes the keyboard off the room that it has, `m_keysTimer` places it again when the keyboard opens, closes, or moves, and waits
    while a finger is down: else a button goes away under the finger that closes the keyboard. Done and Close take no focus, so that the keyboard stays until the finger is up.
  - *A note is kept while it is typed*: 1.2 s after the last letter, and in `saveAllNow()`, when Android puts the program away. Before, it was kept when the field was left.
  - *The bar*: a Close button (a tablet has no title bar; `MobileCare` took the hidden Close of the small window for one of the window's own and added none), with Undo and Redo in the upper row: the lower one has no room for them in German on a tablet that is held upright. Back closes the small window first.
  - *A pen that had gone was still near* (found by A-W16, run 53232314546: two fingers did nothing five seconds after the pen's stroke; older than 0.116). `PenActivity.report()` told of a pen that went up as near, and waited for `HOVER_EXIT`, which comes only after hovering. And `PenInput::feedTablet()` took Qt's
    release for near, and the move that Qt for Android makes of a stroke that was taken away (`ACTION_CANCEL`) for a tip that is down. Now up is gone, and a sample of Android's (`Sample::told`) wins over Qt's events, in whichever order the two come. Where nothing tells (Linux, Windows, a suite's own events) all is as before.
  - **A-W16** (`cs_hands.cpp`): the whole way by hand, with a finger, wide, and with a pen, upright, in German. New for it: `Hand::draw()` (a line over the glass), `Hand::twoFingers()`, and the step `pinch` of `TestInput.java`.
- **Who appears where, the plot grid, the timeline** (Linux 77022b75; how they work: `ui.md`, the section on who appears where). Checks: v0116a (part `story`, `QB_V0116A_PART=story` alone), A-W17.
  - *Held upright the panel is below the table.* Linux measures in letters (48 times their height); a tablet's letters left the table half of 784 units. Under 900 units it is below, whatever the letters (`StoryPage::resizeEvent`).
  - *Close* stands beside Undo and Redo in the corner of the tabs; `MobileCare` would have given it a row of its own. A corner gets no more height than the tabs have, so each tab has an invisible widget 30 units high: the tabs are high enough for a finger with it.
  - *The keyboard for a cell.* Qt brings the on-screen keyboard for a tap into a field; a cell's field opens after the tap, so `CellDelegate::createEditor()` asks for it (not with a real keyboard: `autoSipEnabled()`). The name of a binder item that is edited in the list may need the same; not looked into.
  - *Put away by Android*: `StoryWindow::keepTyped()` in `saveAllNow()`. `PlotPage::keep()` writes what stands in an open cell and leaves the cell open; its "before" is what was written, so that the rest of the typing is no second note.
  - Dragging a scene onto the timeline: a finger rests 300 ms first, as for every drag (`MobileTouch.cpp`). `v0116t` sends the drop alone on this line: Qt's offscreen platform does not drag, and a tablet's drag cannot be played with these events. A-W17 drags.
  - *Dragging was dead on a tablet* (found by A-W17 and A-W18, run 53239074530; in every version published so far). Since Qt 6.12 a `QDrag` is Android's own drag, by way of `QtDragManager.java`, which has three faults in Qt 6.12.1: data without a `text/...` kind arrives as `null` and ends in an exception (every list that
    is put into another order, the timeline, the styles of the mind map); a picture without `setHotSpot()` stands at -10, -10, which Android refuses (`Drag shadow dimensions must not be negative`: the corkboard's cards, text within the editor); and a drop that another app takes is reported as the drag's usual action,
    which is a move nearly always: a view or an editor would take out what was dragged. Only the views of the binder and the outliner set the place of their picture and have text, so their drags worked. `DragRepair.java` (in Qt's package, for `QtDragManager` is open to that alone) is put in Qt's place before Qt starts (`PenActivity`). It uses
    three private fields of Qt's class by their names: with a newer Qt look at A-W18, and at the log for "dragging: nothing is repaired". A page of text as the picture under the finger is made smaller.
    *What the widgets hear meanwhile*: Android takes a finger or a pen from the window a moment after the drag began. The moves until then began the drag again (`QDragManager::drag in possibly invalid state`, run 53242661862), and Qt makes a release of a finger that was taken away: in a text that ended the selection,
    so a word dragged within it was there twice afterwards (found by reading `QWidgetTextControl`; the pen gets no such release). `MobileTouch.cpp` keeps both from the widgets while a drag is on, and gives the release when it is over, at the place where it ended, as Qt does on a computer. The line comes
    still when a text is dragged out of its own view: a timer of `QTextEdit` makes a move of its own there, on every system; the second drag ends at once and nothing goes away for it.
    Tried on a PC with Qt's own Java source and a few stand-ins for Android's classes: 5 of 9 checks fail without it. Not tried: a drag with a real mouse. Android ends the mouse's own events at the start of a drag and Qt hears of no release (a finger's it makes up, a pen's `MobileTouch.cpp` adds); the next press puts it right.
  - *A drag in a test.* Since Qt 6.12 a `QDrag` is Android's own drag (`QAndroidPlatformDrag`, `View.startDragAndDrop()`): the system takes the finger over, and refuses when it knows of none. `TestInput.java` gives its fingers to the window alone, so they start no drag, and nothing says so (A-W17, run 53212143999: 80 good,
    8 not). A case that drags uses Android's command from outside: `input touchscreen draganddrop x1 y1 x2 y2 ms` (a finger that rests first), `input stylus swipe ...` (a pen), in the screen's pixels (`plat::droid::onScreen`). The same case tapped beside the words of a choice: `Round::press()` keeps to the mark and the words now.
  - *A word typed into a list* (found by v0116t on the emulated tablet, run 53212141910; older than 0.116). An editable `QComboBox` completes inline; `QLineEditPrivate::completionHighlighted()` marks the added end on Android only when the field has
    `Qt::ImhNoPredictiveText`, else the next letters go in before it. `mobile::addedEnd()` sets the hint on the box (the keyboard asks it, the field inherits) and on the field (the mark reads its own), for every such field as it is shown. The PC build has Qt for a computer, which marks always: there
    only the checks of the hints in v0116a (part `ends`) fail without it.
- **The welcome project** (Linux c786817e; `resources/welcome/`, suites v0116e, v040, v0950g, v0106a). Its pages are texts of this line's own: a tap in place of a click, the menu place before the key, no window border and no file manager; the page Welcome says once what a finger does. When Linux changes a page, its conflict is solved by hand.
  - Different on a tablet: the small interface is a choice of three, focus mode ends with Exit or Back, the scratch pad cannot take a picture of the screen, printing makes a PDF file, a project is deleted in the Files app.
  - The first entry of the menu View changes its name (Combined Text, Document): a page names it in words, not as a menu place, or v040 does not find it.
  - `pictures/toolbars.jpg` shows this line's window, made on the PC build with a screen of 1500 x 954 (`QB_WELCOME_PICTURE`); the test takes the full interface, which a window of that size does not get by itself.
  - v040's check of Make a Fresh Copy fails on the PC build: that computer has a trash.
- **The server as the main one of a project** (Linux f6dff7a3; `live-sync.md`, first section). The rules are the core's and the same on every system. Suite v0116h needs the real server, so it is in Linux's line; on a PC build with this line's code it passes (110 checks).
  - *Transfer Hosting...* has two sentences above its list. `pickItem()` in `LiveSyncDialogs.cpp` breaks a line that is wider than the screen; `QInputDialog::getItem()` does not. Checks: v0116a, part `transfer`.
- **Tests written on a PC that fail on a tablet** (run 53212141910, suites v0116s, v0116e, v0116g, v0116t):
  - *A touch goes to the window*: `QTest::touchEvent(w->window()->windowHandle(), ...)` with `w->mapTo(w->window(), p)`. Given a widget inside a window, Qt looks for the front window at that place (`topLevelAt()`): on a tablet every window fills the screen, and the touch went to another one.
  - *A part in a process of its own*: `qbtest::selfProgram()` and `qbtest::selfArgs()` (`tests/qbtest_child.h`). An app cannot start its own file.
  - *No fixed wait for a table that follows* (30 ms, but after the first painting, which takes longer there): `until()`, or `soon()` in `v0116_story.h`.
  - *What the program's filter does is missing in a suite* that does not call `mobile::installCare()`: v0116t typed into the time field without the mark of the added end. And `hasFocus()` asks for the active window, too, which Android chooses: `window->focusWidget()` says which field has the keys.
  - *Lines of a page chosen by their number*: a tablet's letters break them elsewhere. v0116r drew beside lines 3 to 5, and there one scene ended and the next began: two marks, one for each, as it should be. It looks for three lines of one document now.
  - *A button that leads to the text* ("Open" of a scene) puts the main window in front. The walk through all menus (A-X, A-T, A-P) calls its window back then, and reports it as a fault when anything else does that.
- **Other letters, another density** (Linux 991d2e5d; `test-suites.md`, first section). On the PC build: `QB_HOST_LETTERS=1.1` for larger letters, `QT_FONT_DPI=106` for a screen whose units are not its pixels (GitHub's tablet has one pixel in a unit, a real one has not). The windows of 0.116.0 pass with letters of 90 to 120 %.
  A check that compares `grab()` with a picture of its own takes the size and the density of the grabbed one.
  - The revision window's lower row (`fitBar()`) keeps its English words in the narrowest window here: Undo, Redo and Close are in the upper row, which is 657 wide at the least.
- **The NAS's texts** (`nas-server/compose*.yaml`) are copies of Linux's files that change with every version. 0.114 and 0.115 still had those of 0.113. `tests/version_lines_tests.py` compares them with the version line.

## Android 0.115.0: the height of a window whose text wraps, the colors of the format bar, and a test that held the tablet up (2026-12-31)

- **Lines cut in half in a window with a long text** (A-W09, run 53006866243, upright: the question about other locks of a server, with long names). `QWidget::adjustSize()` reckons the height for the width that the window asks for, and gives it two thirds of the screen's width at the most
  afterwards: 624 units were wanted, 613 given, and the text needed a line more. `roomForTexts()` in `MobileCare.cpp` gives a dialog the height that its layout needs at the width that it has, when it is shown and when the tablet is turned; also when a Close row was added to it. A PC's screen is
  wide enough for all of these windows. A window that calls `adjustSize()` later gets the short height again. Checks: v0109c, v0112n, A-W09.
- **The colors of the format bar** (A-W13, the same run and 53017222054). (1) Android's Back put the program away while they were open: their window has the type `Qt::ToolTip`, so it is no popup for Qt and no window for `closeTop()`, which looks for it now, before the help texts: a pen that is
  still above the button brings the button's help text up over the colors, and Back closed that alone. (2) The second tap did not always close them: a tap brings the button an `Enter` first, the wait for a resting mouse (350 ms) began, ended after the click, and "opened" the colors again, as if the
  mouse had done it, so the next tap counted as the first one. The wait does nothing now when they are open. The same happens with a mouse that clicks sooner than that, on a PC, too. (3) A pen lifts beside the button now and then, and what it passes over there was a "leave": the colors closed after
  450 ms, as they do for a mouse. What a tap with a pen or a finger has opened stays now until the next tap (`pointerGone()`). `ColorPickButton.*` are Linux's files. Checks: v0109c, v0115b, A-W13.
- **A test that held the tablet up** (A-W14, both runs). `plat::droid::keyboardEdge()` asks Android where Qt's view stands, and the program's thread stood still until the answer came. While the on-screen keyboard opens, it asks Qt for the text at the cursor, and Android's thread stands still until the
  program's thread has answered: both waited for four seconds (the times in `ime-log.txt` are exactly 4.0 and 8.0 s apart), and the test went on with the window's place of before. So it said that a field stood behind the keyboard that the picture shows above it. `windowFacts()` answers the keyboard's questions
  meanwhile (`sendPostedEvents` for Qt's input context alone). A new question of a test to Android's thread has to do the same. The program itself never waits for Android's thread in this way.
- **Join a Project did not say what is wrong with a copy that cannot be opened** (`v0115j`, run 53006863638, on the tablet alone; new in 0.115.0). A list without a current line takes its first one when it gets the focus, and does not select it. A tablet's window has the focus as soon as it is shown, so
  the line was current before `choose()` came, only the selection changed then, and nothing listened to that. The same happens on a PC when the first line is clicked. The window listens to `itemSelectionChanged`, too, now (`LiveSyncDialogs.cpp`, Linux's file). Check: v0115j.
- The script beside the emulated tablet takes small letters, digits, and spaces for `input text`: a period is `input keyevent 56`. A finger that rests on a blank line asks for the text's menu, and the next tap only closes that. A short tap can become a long one on a busy emulated tablet: while the
  colors closed, one of 80 ms lasted half a second. A-W13 looks for the menu, closes it, and taps once more.
- **The first menu of `v0109c`** (see 0.114.0, "Open"): run 53023740028 has the answer. It came after 3745 ms, and the suite had waited 3 s: until 3.3 s no window of the program could be drawn, because the first surface for a menu was being made. The first one has 15 s now, every later one 3 s as before.

## Android 0.114.0: the patches of RNP, and packs of their own run

- `packaging/android/android-crypto.sh` read only the tags and commits from `tools/get-crypto.sh`, never its patches. So the fix of CVE-2026-144690 (0.102.0) was not in any APK until 0.114.0, although `security-watch.json` and `licenses-extra.json` said it. The script reads `RNP_PATCH` and
  `RNP_PATCH_2` now, stops when `tools/crypto-patches/` holds another patch than these, and has their checksums in its stamp; the recipe of the pack has them, too.
- `android.yml` with the input `packs` makes the two packs `crypto-arm64-v8a` and `crypto-x86_64` and nothing else (about 15 minutes); their `pin:` lines go into `QB_ANDROID_PACKS` of `android.yml` and `android-system-test.yml`. The normal build publishes only the packs of arm64-v8a.
- The two test scripts stop at once when the encryption libraries could not be made: the program would be built without encryption, and hours of tests would run for nothing.

## Android 0.114.0 beta: the tablet's name, and the words in no picture of the screen (2026-12-30)

- **The name**: `QSysInfo::machineHostName()` is "localhost" on Android, and an app gets no better name without asking Android's settings. `syncsafe::systemName()` ("Android Device") takes its place everywhere, and `syncsafe::givenName()` takes a kept
  "localhost" (`app/deviceName`, `livesync/deviceName`, `livesync/device.json`) for no name at all, so it changes with the first start; the device's key and id stay. The others learn it with the next presence message (`Service::applyDeviceName`).
- **A code of the tablet's own in lock files**: `syncsafe::machineKey()` was made from `QSysInfo::machineUniqueId()`, which looks for `/var/lib/dbus/machine-id` (read in Qt 6.12.1), so it was empty, and then from the host's name: "localhost" on every
  tablet. In a folder that a sync program carries, a tablet took another one's lock for its own left-over one and opened the project without a word (read in the code of 0.113.0, not seen at a writer's). Now it is made from `Settings.Secure.ANDROID_ID`
  (Android makes it for the app on this device; it stays when the app is installed again). `sharedMachineKey()` is the code of before. `fromHere(key, when)` decides for locks, the lists of documents (`WorkMarks`), the journal of a save, and an unfinished change of
  the encryption: what carries the old code is this tablet's only when it was written before this version was installed (`PackageInfo.lastUpdateTime`), so nothing that 0.113.0 left behind keeps a tablet out, and a tablet that still has 0.113.0 is another device.
  The window's state is read from the old code's file when there is no own one yet; that file stays. Checks: `v0114t`.
- **Check and Clean Up on a tablet** (`ProjectCheckDialog.cpp`): **Save the Numbers...** offers the folder of the projects, because what Qt calls Documents is inside the app; the window that asks for the six words is one of its own (`checkWords`) with `qbSecret`; `qbShrinks` lets the
  window stand above the on-screen keyboard. The look runs in a thread of its own; with another app in front Android stops the window's thread, or the whole app, and it goes on afterwards (A-W12). A backup is read into memory when four times its size is free, an encrypted one when three times is (`ProjectCheck.cpp`, `treeOf`), so a small tablet names large ones as too large. Not measured on a real tablet.
  The cleanup (`ProjectCheckDialogClean.cpp`): the window has two rows of buttons here, because six buttons in one were 836 units wide (German, a PC's fonts); a tap on the date of a backup does what a tap on its tick does, which is smaller than a fingertip. **Show the Folder** goes through `MobileOpen.cpp`. When Android ends the app in the middle, the next opening brings the files back, as after a crash.
- **Read Aloud** (`ensureReadAloudPacks`): the voices that are missing come by themselves here, too, about 86 MB for a language. The program does not ask what kind of connection the tablet has, before 0.114.0 neither (another language chosen on the page fetched them as well).
- **The words of a recovery sheet**: a widget with the property `qbSecret` (the sheet, the windows for the six words, the old wizard's words) puts `FLAG_SECURE` on the app's window from its show event on, before its view is made, and `MobileSecret.cpp`
  takes it back when none of them has been in sight for two looks (400 to 800 ms), so that the last picture with the words is gone from the screen. The flag is for the whole window of the app: Qt's dialogs are views in it. With the
  app put away the flag stays, so Android keeps an empty picture for the list of recent apps. Android 9 to 11: not known whether Android hides the views of an app whose window got the flag later (the emulated tablets have Android 16).
- A new window that shows a secret needs the property and nothing else; Linux and Windows do not read it.
- **Parts put back out of the APK** (Linux's cleanup of old options; how it works: `runtime-and-addons.md`, 0.114.0). `bundledFolder()` is `assets:/full-addons`, or `QB_BUNDLED_ADDONS`. A package in an asset cannot be opened as a file, so
  `bundledPackage(id)` looks by the file's name (`<id>.qbpkg`, `<id>-android-*.qbpkg`), and `putBundledBack` copies the package to a temporary folder first (its own message when there is no room). The first start of an APK still goes through
  `mobile::installFullAddons` (one mark for each APK, `apkStamp()`); it asks `installBundledDue()` now. Up to 0.113.0 it asked for a mark without the stamp, which nothing had written since Android 0.100.0, so every start copied all the engines
  out of the APK into the temporary folder and threw them away (found by the PC build of the tests, 2026-12-30; `v0114o`, firstStart). Every later start compares the files' sizes (`bundledDue`) and writes one line "parts out of the app: ...; missing: ..." into the log. `QB_AI_ENGINE_BUNDLED` and `QB_AI_ENGINE_SOURCE` are gone.
- **Transcription Model is in the APK** (`assets/full-addons/transcription-model.qbpkg`, made by `android-ci.sh`; its library was there since 0.100.0). Before, no package of it for Android was published, so the folder that says that it is
  switched on never existed and a model file of one's own could not be used on a tablet (read in the code).
- **The interface 1.9 of a tool** (`Host::modelFiles`): came over from Linux with a `dynamic_cast<QObject *>`, which finds nothing across a plug-in's border here (see "Type information across libraries"), so the list of the AI models had no dictionary of the
  Translation Helper, and **From Folder** did not take its files (`v0111i` on the emulated tablet, run 52873976398; the PC build cannot find it). Never in a release. `tests/android_code_tests.py` reads the source for such a cast now: run it after every take-over from Linux.
- **Open** (`v0109c`, runs 52873976398, 52882424120, and 52924199503): the first menu of the suite, 0.2 s after a new window, did not come within 3 s; every later one did. In two other runs on tablets and 50 on a PC build all came. The third run wrote down what happened: the
  menu was shown and got the keys, nothing hid it, but Qt had not said that it could be drawn. The menu code has not changed since 0.113.0. The suite now waits 20 s more, says whether the menu comes late or not at all, and writes down what Qt says of its windows' surfaces
  (`qt.qpa.window`); it always prints how long each menu took. Run 52938893857, alone on a tablet: the first menu took 1396 ms, the seven after it 280 to 403 ms (5 to 7 ms on a PC). So the first one is
  slow on an emulated tablet, which draws without a graphics chip; that it only came late in the three runs is likely, not proven. Not known: how long it takes on a real tablet.
- **What the Add-on Manager lists on a tablet**: only parts with a package. The writing tools without one, the importers, and the library of Live Sync over the internet are libraries inside the APK and cannot be switched off there. The app
  has no *Extra Video and Audio Formats*: `QtPlayer.cpp` says of a format without a decoder that it has to be converted, and names no part.

## Android 0.113.0 beta: a key for every project, and what is Android's own (2026-12-29)

- Taken over from Linux (ee7fe8c3) as one patch, with Linux's late-10 to late-12; how the parts work: `live-sync.md`, the section "0.113.0". The manual, the guides, and the welcome project have the texts of 0.113 since Linux f0ac26f2 (not in test version 1); a tablet's say that the sheet is written by hand.
- **The recovery sheet is written by hand.** A tablet's `QPrintDialog` knows one printer, "Print to File (PDF)": the six words would lie readable in a folder of the tablet, and in whatever copies that folder. So `RecoverySheet.cpp` has no
  Print... here, and its texts do not speak of printing. Android's own print service (`PrintManager`) reaches real printers; nothing in the program uses it yet.
- The fields for the words have `Qt::ImhSensitiveData`, so that a keyboard app is asked not to learn them (Qt's description of the hint; not checked with a keyboard app). **Not built:** Android's list of recent apps and a screenshot can show
  the six words while the sheet is open (`FLAG_SECURE` would prevent both).
- **Questions about access need an app in front**, like the server's (0.112.0): `LiveSyncUi::watchAccess`. The window of the device that waits, too. A question that was put off with **Later** does not come up again at every return
  (`m_askSeen`); it stays in the menu.
- **A small window goes up above the on-screen keyboard** (`MobileRoom.cpp`, `lift`): the keyboard is about 450 units high (measured on an emulated tablet of 1280 x 800 units), and an Idea Tab Pro held wide has 920. Qt keeps the field in sight and nothing else, so **Test**, and the line that names a
  mistyped word, were behind it. It does not go down again when the keyboard closes: the tap on its button closes the keyboard, and the button would leave from under the finger. A window taller than the room stays where it is.
  Except one with the property `qbShrinks` (a dialog whose page is in a `QScrollArea`; so far **Decrypt a Project...**): it gets the room's height, the field in sight, and its own height again 700 ms after the keyboard has closed, so not under the tap that closed it.
- **Where the keyboard begins** (`keyboardTop`, since 0.109.2 wrong by the status bar, 24 units on the emulated tablets): Qt's coordinates start below the status bar, `QScreen::geometry()` has the height of the whole screen. The screen's height less
  the keyboard's was too low, so the text's view ended behind the keyboard, and so did the buttons of a lifted window. Seen in the pictures of A-W11 and A-W07, not in their checks, which reckoned in the same way. The rectangle's own
  top is in Qt's coordinates (three measurements, wide and upright: 682, 1722, 656 pixels, the keyboard in the pictures 48 lower). The checks count from the screen's lower edge in pixels now (`plat::droid::keyboardEdge`).
- **The window went up for a short text** (found by A-W07, run 52607039855; read in the code: since 0.109.2). Qt chooses by the field's height (below, 0.109.2, "The keyboard lies over the window"; the same in 6.12.1, read in the compiled classes: a height up
  to the place where the keyboard begins gives `ADJUST_PAN`), and the editor is as tall as its text: longer than what is left of its view above the keyboard and lower than the room above it, about 8 to 14 lines on the emulated tablet. A tap calls
  `QInputMethod::show()`, the only moment at which Android's side is told of the field, and Android moved the window up by 143 units, for the end of the text. While the view ends above the keyboard, Qt is told of a field as tall as the screen (`fieldForQt()`,
  given by `Room::look()` and `Handles::tellPlace()`, because `QWidget` tells the real height at every change; in `look()` after the view has got its new end, which changes the editor's height: before it, run 52611733089 failed as without the repair). A small field
  is told as it is, and the window goes up for it as before. After that the keyboard's rectangle can stay the one of the moved window: `keyboardTop()` keeps the highest place the open keyboard had in a window of that
  size. Checks: v0109c, A-W07.
- **The document's notes lay behind the keyboard** (found by A-W07, run 52614999383, a tablet held wide; read in the code: in all released versions). They begin below the place where the keyboard begins and are 307 units high: too tall for Qt to have the window
  moved (in Qt's code a third of the screen's height, 267 units here, or what was above the keyboard when Qt measured it; the first one fits what was seen), and too low for `Room` to shorten. The lower one of two editors with a long text was the same case ("Not
  solved" below, 0.109.2). `Room::look()` calls such a view `Behind`: it gets the height that fits above the keyboard, and Qt is told of the lower end of that part, not higher than Qt's limit (`movedFor()`), so that Android moves the window up for it. `Room` reckons
  with the place that the keyboard has before the window goes up, so nothing changes back and forth. Checks: v0109c, A-W07.
- **A tap while the window comes down was lost** (found by A-W07, run 52619158287; why: run 52624614471 with Android's own log of its keyboard). `QApplication` gives the focus to what a finger comes down on at once (`TouchBegin`), and `QWidget::focusOutEvent()` closes
  the keyboard when a text field loses it. So the window that was up for a field goes back to its place while the finger is on the glass, and the finger, which has not moved, goes up in another place of the window: the tap was taken for a swipe, or went to the wrong
  thing. `PenActivity.touchDispatched()` gives every touch the places of the moment when it began: the distance that the window has gone since is added (`View.getLocationOnScreen()`, which knows of Android's move). Between two text fields the
  keyboard closes at the press and opens again at the tap, as before.
- `Room::look()` looks once more 600 ms after the keyboard has opened or closed: in run 52624614471 the notes stayed behind it, and no line of the log said that `Room` had found the keyboard's place (why is not known; it says so in the log now, "begins at").
- **A submenu closed, or another one came, just before the tap** (`MobileTouch.cpp`, case `QEvent::Timer`; A-P24 and A-P01 of run 52662459041 with the pen, seed 604336, A-X07 under 0.112.0 with the mouse; in all released versions, no text touched).
  Qt gives a submenu that the pointer has left a second (`QMenuSloppyState`, 1000 ms), but its timer runs from the lift's moves after the tap that opened the submenu, and on and on while the pointer rests on its entry. When it ended just as the pointer
  passed beside the menus or over the next entry, Qt closed the submenu (A-P24: "Blue TV" of Change Icon > TV did nothing) or put the next entry's in its place 17 ms later (A-P01: "Blue Way-Station" was chosen for "Green TV"). Now the timer counts
  only when the pointer has been away from the front menu and from the entry that it was opened from for `kMenuAway` (700 ms); else it begins again. A pen beside all menus closes nothing: it only comes from there, or is taken away. A mouse there closes
  them after 1 to 2 s (1 s before), and a pointer that rests on another entry gets that entry's submenu as before. Checks: `v0109c` at five moments around Qt's second, `passOverRound` in the pen's cases (`cs_hands.cpp`).
- **A backup from anywhere** (from Linux f14d7317): the program's file windows are Qt's own on a tablet (`AA_DontUseNativeDialogs`), so **Another Backup File...** gets a path, not an address of Android's file picker (`content://`), and with the
  access to the shared folders it can be read. `MobileFiles.cpp` puts the Download folder at the side of the window. Without an open project the restored one goes into the shared folder for projects, which the start makes.
- **Decrypt a Project...** (from Linux 45e41ca7) offers the folder of the projects for the copy: `QStandardPaths::DocumentsLocation` lies inside the app on a tablet, where no other app can read the copy. The guide's sentences for a tablet (`docs/encryption-guide.md`, both
  languages): the sheet is written by hand, a backup from elsewhere lies in *Download*, and the commands for GnuPG need a computer.
- **A test version has a folder of its own**: "Documents/Quillbinder Test" (`foldersIn`, by the id's end `.trial`), beside the released app's Documents/Quillbinder. Before, a test version with the access to the shared folders used the same
  one, so it had to be kept inside the app, and there it cannot read a backup that lies in the Download folder. The start check on the emulated tablet says when the released app's folder was touched.
- Back to Linux from Windows, taken over as well: a folder's rename is tried again (`OldVersion.cpp`), the ZIP reader is closed before a rename (`Backup.cpp`); both are for Windows and change nothing here.

## Android 0.112.0 beta: encrypted projects on a server, and what is Android's own (2026-12-27)

- Taken over from Linux's branch (931efa5a, then 84da5198 and cf8ff67e) as patches; how the parts work: `live-sync.md`, the section "0.112.0". The server itself is Linux's.
- **A question of the server needs an app in front.** Between "not Active" and "Suspended" Live Sync goes on, so a question could come while Android puts
  the app away. `LiveSyncUi` shows it only at `Qt::ApplicationActive`, and at every return it shows what `vaultQuestions()` still has and no window shows (`isVaultAskOpen`: a
  window that is open stays, else its passphrase window would go with it).
- **"At home"** (`serverlocks::isAtHome`): Android gives an app no link messages (API 30 and later), so Qt has no type for an interface (`Unknown`), which counts as a
  network card; the names decide: `tun` (every VPN of Android) is none, and neither are the mobile networks (`rmnet`, `ccmni`, `pdp`, `wwan`, new here). `v0112n`, part `home`, prints what the
  tablet has.
- **The server's page in the tablet's own browser**: Quillbinder is behind it then and answers nothing. The server's service calls every device each 20 s; the keys for the setup are asked for only up to a
  minute after the page was last looked at (`kKeysWantedMs`), an Emergency Opening for ten. The manual says how to go to and fro.
- **A-L02**: the stand-in for the server is a `Service` with `Config::server` in the case's process.
- **A tablet without Android** (tablet 4 of the suites' run 52349505139): Google's system image did not come through ("Package path is not valid"), so 26 suites never ran, and the job
  was green; only the run's FULL record (`ended=134`) and the release gate said so. `android-tests.sh` now fetches three times, as `android-system-test.sh` does since 0.109.2, and a tablet
  that runs nothing ends with 1 in both. After a complete run look at `ended=`, not only at the jobs.
- **Open** (A-X07 of runs 52326220600 and 52345978789, seeds 473586 and 479753; clean alone in 52352455209): under the mouse the submenu "To Do" of
  the binder's menu (Change Icon > To Do > Fail) closed by itself between the click that opened it and the click in it, so that one went to "Duplicate"
  below. The way was the right one (level into the submenu, then down; compare A-X06 under 0.110.0). It opens to the left; it closed at the pointer's
  step onto the left edge of "Change Icon" (x 1219 of 1219), about 1000 ms after that menu was entered, the program having been busy for 460 ms before.
  The program's part (`MobileTouch.cpp`, `MobileCare.cpp`) is that of 0.111.0. Not repeated with plain Qt 6.12.1 menus of the same places on Linux (left
  and right, every pixel of the edge, pauses up to 1200 ms, a menu that scrolls); the cause is not known. A fault's line "the program was given" now
  has the times, and the moves, timers, "entered" and "left" of the menus before one went: read that first when it comes again.
  **It came again with the pen, the cause is known, and it is repaired in 0.113.0** (`MobileTouch.cpp`, `kMenuAway`; section 0.113.0 above).

## Android 0.111.0 beta: Linux 0.111.0 taken over, and what is Android's own (2026-12-26)

- **A test version beside the released app**: the APK that `android.yml` keeps (started without "release") has the id `...quillbinder.trial`, the trial key,
  and, new, the name "Quillbinder Test". At its first start choose "Keep Everything Inside the App", or both use Documents/Quillbinder.
- Taken over from Linux's patch against 0.110.0 (d2e56e9) with `git apply --3way`; left out: `nas-server/`, `translation-server/`,
  `release.yml`, `release-notes.py`, the random test (`lsr`, `lsprobe*`) and the server's suite `v0111n`. `src/core/collab/` is Linux's but for
  `LocalLink.cpp`, a permission bit in `Service.cpp` and `MulticastLock*`; a fault there goes to the Linux thread and is repaired for all.
- **Put away** (`mobile::saveAllNow`, at the first state that is not Active): the project is saved, then `MainWindow::handOverToLiveSync` waits until
  the Live Sync service (in this process) has the changes in its own files. While Android puts the app away Qt runs its event dispatcher
  without timers and sockets (`goingToStop`), and at Suspended every event loop stands (`QAndroidEventDispatcherStopper::stopAll`): a wait
  with a `QTimer` ends when the app is back, if ever. So `ServiceClient::waitForTheService` delivers the posted events by itself; the service
  answers through `MemLink` with nothing but those. (Only that wait: `flush`, at the closing of a project, waits for the host and needs the sockets.)
- **Back again**: the clock of Live Sync (CLOCK_BOOTTIME) has gone on; `SilenceWatch` sees the gap and gives the other device 5 s to be heard,
  then the connection is closed and the tablet goes on alone (`live-sync.md`, the section on silent connections).
- **A tool's own object**: `Host::modelStore` (tool interface 1.8) goes through `PluginManager::toolObject` like the older interfaces; a
  `dynamic_cast` from the tool's interface gives nothing on Android. `addToolForTests` registers the object, too.
- **Fonts of a project**: Qt's font list on Android is FreeType's (`QFreeTypeFontDatabase`), so `fontfaces::filesOf` names the files as on Linux. A
  font of the tablet's own (Roboto, Noto Serif in /system/fonts) is sent like any other font: a computer does not have it.
- **The system test's fifth second process** (`ChildActivity5`, `QB_CHILD_PAUSES=1`) has no `android.app.background_running`: Android and Qt stop it as
  they stop the app itself. The other four keep running, which hid all of the above. **A-L01** uses it: the screen off and the app ended
  there, 45 s of screen off, another app in front with the connection gone, the host put away.
  Qt takes that setting from the environment (`QT_BLOCK_EVENT_LOOPS_WHEN_SUSPENDED`, set from the manifest before `main()`), and the launcher hands
  the test app's whole environment to the child: it leaves this variable out, or the fifth keeps running like the others (it did in the first
  run, 51973697511; the case now asks whether the program answers while it is away).
- **A test tablet whose app had no folder of its own** (2026-12-27, tablet 5 of the run 52082826900, before that tablet 13 of 52070150806): Android's log
  says "Failed to ensure /data/user/0/.../files: mkdir failed: ENOENT" from the first case to the last, and every case that starts a second program
  fails ("every slot stayed busy for 60 s", in the case's `program.log` or `variant-*.log`; S-F03 and S-F09 say "the service did not end in 30 s").
  A tablet's fault, not the program's: the same cases were clean on another one. The likely cause (a guess): the app was installed while Android,
  whose framework is started again for the German keyboard, had not yet unlocked the user's storage. `install_app` in
  `android-system-test.sh` waits for that, looks for the folder, and installs again when it is missing; `fresh` looks before every case.
- The handover tool knows the kind `fixed` (Linux, 2026-12-22); this line's older entries (`defect`, finished) count as fixed.

## Android 0.110.0 beta: Hy-MT3 7B and Context in the Translation Helper (2026-12-23)

- The function, the reasons and the figures: `runtime-and-addons.md`, the section at the top (Linux's, the same code here).
- **Android's own**: `android-ai-engine.sh` builds `libllama.so` at Linux's pins (`tools/get-ai-engine.sh`: LLAMA_TAG, LLAMA_COMMIT; it stops
  when llama.cpp's ggml is not the pack's), `android-engines.sh` puts it into the package "ai-engine" 1.4, which the APK carries. A new recipe:
  the pack `aiengine-arm64-v8a` is pinned in `android.yml` and `android-system-test.yml` (the emulator's x86_64 is built from source). A new
  library of the engine also belongs on the list of `preloadEngineParts` in `core/AiEngine.cpp`: without `libllama.so` there the whole engine did
  not load (S-F14; the suite packpins compares the two).
- **Memory** (measured on a PC, not on a tablet): Hy-MT3 7B small works in 3.2 GB; with 2.2 to 2.5 GB free a short sentence took 41 s, because its
  file was read again and again. So the helper asks for 3.4 GB of free memory. A tablet with 4 or 6 GB has no good model.
- The suite `translator` runs on the emulated tablet as on Linux. `v1100a` copies the dictionaries out of the APK first, as `v1000b` does: a suite
  has no start of the program that would do it (run 51508161256: no dictionary, so no marks, 8 failures; the program was right).
- **A case that needs a new start of the app** (A-A01, A-R03, A-U01, A-E01, A-C01) asks the script for it with `nextStart("<variant>")`
  (`subcases.txt`, the case `<case>@<variant>`, counted by itself), not with `subCase`: that is a second process in a fresh home since 0.106.0,
  without the model, the passphrase or the settings of the first half, and nobody looked at its answer. So A-R03 was "clean" while
  Qwen3 translated nothing (run 51489782746), and A-E01's and A-C01's second halves failed unseen. `relgate` watches it.
- **S-F09's arrival times** come from the answers with the shortest ways now (`arrivalTimed` asks both programs again for a second at most).
  Run 51532967066 failed the goal of 0.5 s with "644, 321, 395, 543, 509", each up to 187 ms off. The goal and the limit are the same.
  The goal is missed in about half of the runs on emulators, in 0.109.2's (2 of 5 complete runs) as in 0.110's (4 of 5): the median is 0.50 to
  0.62 s there and 0.09 s on Linux. The case's facts now say how much of it passes until Desk's message leaves, and how long both programs were
  busy at a stretch (driver.cpp, `pulse`). Run 51560309469 (clean; 208, 453, 406, 419, 374 ms): Desk's program was busy for more than 100 ms at a
  stretch 44 times while it typed about 100 keys (229 ms the longest), Laptop's 29 times (153 ms); Desk's message left 0 to 220 ms after the key. Two
  emulators that draw without a graphics card share one machine; a real tablet has not been measured.
- **Test, not program**: A-X06 of run 51555209319 (seed 106290), "Change Icon > To Do > Fail (Red Cross): runs another command: Rename". The mouse went
  straight from "To Do" to an entry further down in its submenu, across the row "TV", which has a submenu of its own: after 225 ms
  (`SH_Menu_SubMenuPopupDelay`) Qt closes the open submenu for it. Tried with plain Qt menus on Linux: 200 ms on that row and the submenu stays, 250 ms and it
  is gone. The emulator needed longer for the way. `approach()` now goes level into the submenu first, as `slideTo()` did already.
- **A crash in `QMenu::internalDelayedPopup()`** (A-X07 of run 51532967066: SIGSEGV, address 0x8; once in all runs so far, the code of 0.109.2 is
  the same). A timer opens a submenu; `QPlatformWindow::setVisible()` hands out what waits in the middle of that; the pointer's event closes the
  menus, so `QMenuPrivate::hideMenu()` sets `activeMenu` to null, and `internalDelayedPopup()` goes on with
  `sloppyState.setSubMenuPopup(..., d->activeMenu)`. `closesTooSoon()` had kept the window, not that pointer. `PointerEvents::isComing()` now
  holds pointer, pen and touch back while any window is in the middle of being shown (same level of the event loops, so a dialog that
  comes in between gets everything), and keys while a menu is; Back and the menu key never wait, Android asks for their answer at once.
  A-I01 makes that moment on purpose (six times: a click beside the menus, Escape). Linux and Windows: read in Qt 6.12.1, not tried: xcb and
  Wayland hand nothing out there, Windows leaves the user's input out (`ExcludeUserInputEvents`).

## Android 0.110.0 beta: beta and stable in place of rc (the user, 2026-12-22)

- **The label** (`APP_VERSION_LABEL_ANDROID`) is "beta": tag `v0.110.0-android-beta`, APK `Quillbinder-0.110.0-beta-android-arm64.apk`,
  "0.110.0 beta" in the program, the README, SECURITY.md, CONTRIBUTING.md, the release's text ("a beta version"). As Linux 0.109.4
  (21504275) and Windows 0.109.2 (87e2ec3a). The label is never compared: the update from 0.109.2 rc4 goes by the number.
- **verlines** fails on an rc label and on "rc<n>" or "release candidate" in the pages a reader sees; v0930e also passes with an empty
  label now (its APK name had "--" then), as v050 did.

## Android 0.109.2 rc4: fingers and pens (2026-12-22, a 12-inch tablet with Android 16, no keyboard, no mouse)

- **A finger in submenus** (`MobileTouch.cpp`). A touch gives the touched window the focus; Qt then puts that popup at the front of
  `QApplicationPrivate::popupWidgets`, and the next press (in the submenu) is one beside the front menu: everything closes. The
  finger's filter gives the press to the menu that is under it (`inMenus()`, `menusInOrder()`). All 79 submenu entries of View were
  dead, the first level worked. Without a finger the order is right, so mouse, pen and triggered commands never showed it.
- **A pen's place** (`PointerEvents`, a `QWindowSystemEventHandler`; needs `Qt6::GuiPrivate`). Qt 6.12.1's `androidjniinput.cpp`
  (tabletEvent) has `mapFromGlobalF` where `mapToGlobalF` is meant: the global position is wrong in each window that is not at
  the screen's top left. Put right before Qt handles the event; a second event sent instead leaves Qt's own state of the pen
  (`pointData.state`) stale when a dialog's loop runs inside. To be taken out when Qt has the fix.
- **A pen's side button** (`PointerEvents` too): the same function casts Android's `getButtonState()` to `Qt::MouseButtons`. That fits
  the old number 2; since API 23 a pen says 32 or 64 (`BUTTON_STYLUS_PRIMARY`, `_SECONDARY`), which are Qt's extra buttons:
  no right-click menu, no selecting in Handwriting. Found by A-P02, A-P09, A-P16 on the emulator (the pen's menus did not open).
- **Windows of type `Qt::Window`** (add-on windows, Styles, Quick Reference, mind map, Objects): Qt for Android opens them
  maximized (`defaultWindowState`). `care()` made them smaller; QWidget then drops its own maximized state, the QWindow
  keeps it, and a maximized window's Android view fills the screen whatever its geometry says: drawn at 0,0, its taps looked for
  8 x 26 units further. `keepsFilling()`: still maximized, it gets the whole area; given a size of its own by the program, the
  QWindow's state is taken back first. Dialogs (`Qt::Dialog`) were never maximized and had no fault.
- **A Close row** also for windows that are no dialogs and for `Qt::Tool` dialogs (Styles) when they have no
  `QDialogButtonBox` (`hasClosingButton()`, `isOurs()`); any push button counted as one that closes before. `Qt::Tool` dialogs are now
  fitted and go with Android's Back; they are not brought forward (the text keeps the keys).
- **The text's menu with a finger**: a tap on selected text, or (`menuWithoutWord()`) a rest of half a second where Android's own
  long press selects nothing, looked at 200 ms after the finger went up.
- **Focus mode.** `care()` fitted the full-screen window like a dialog with a title bar, so the main window's menu bar showed over
  it (`fillScreen()`). The control bar followed `QCursor::pos()`, which a finger does not move and a pen's touch ends: on a
  tablet a tap at the bottom edge holds it (`CompositionWindow::eventFilter`, `m_barHeld`). It also stays while its zoom list is
  open. The user: no menu bar at the top, as on Linux.
- **The window larger than the screen** (`fitToolbars()`, `fillMain()`). A maximized window's Android view always fills the screen,
  but the QWindow keeps its own size: `QLayout`'s least size made it grow (an upright arrangement in a wide window), and the
  larger picture was drawn from the bottom up, without its top (menu bar, the first toolbars), until the next turn or start.
  `SetNoConstraint` on the main window's layout, and `fillMain()` after each change of size or state.
- **The shape of the window** (`MainWindowPanes.cpp`): the keyboard's rectangle is in pixels, not in units; the panes go by the
  window's size without the keyboard.
- **A window or menu that did not appear** (`MobileShown.cpp`, `WindowOnScreen.java`). A-T19 of run 51296859707 (c27a9fd): `fontDialog` opened
  from `styleEditDialog` was visible and modal for Qt, the picture of the screen did not show it, not even an edge, and none of its 34 taps reached
  any widget (they went to a window that the modal one blocks). Not seen again in 12,864 openings (run 51321908969).
  - **Cause** (read in Qt 6.12.1's `QtWindow.java` and in Android 16's compiled classes; seen, not provoked by chance): a `QtWindow` begins `INVISIBLE`, and all it is told later (its place, its
    surface, that it is shown) comes with `updateWindow()`: `removeCallbacks(m_applyUpdate); post(m_applyUpdate)` on Qt's thread. `View.post()` is not
    safe there while Android's thread attaches the view (`addWindow`, a moment before): it reads `mAttachInfo` (still null), and what it then puts into
    `mRunQueue` comes after `dispatchAttachedToWindow()` has emptied that queue. Nobody runs it; the view stays hidden, at the default place (0,0, the whole screen), until Qt's next
    `updateWindow()`. A dialog mostly gets one as it is fitted, a menu does not. Seen in run 51364724093 (A-T06, A-T07): submenus "hidden 0,0 2944x1680" 250 ms after they
    opened, one of them still at that place 680 ms later.
  - `seeThatItShows()` asks 250 and 1500 ms after a window or a menu is shown, behind Qt's own calls in the same queue. Hidden: the platform window's `setGeometry()` with the
    same geometry makes Qt post everything again. Behind another or of a wrong size: only when it is so again 150 ms later and Android has nothing left to place (`placing()`).
    The first form of the check (2fb8248 to 44ca856f) stepped in at once and did harm: it made a hidden view visible, without a surface and as large as the screen, and
    it brought a menu before the submenu that had just opened. What was wrong stands in the log ("is open and not on the screen: hidden | behind another | size").
  - A view that gets its size back shows the picture that was drawn for the wrong size, stretched, and Qt does not draw a new one by itself (the window took taps and showed one
    blurred corner): after a finding the window is told to draw itself.
  - When Qt posts to the view through a handler of the main thread (`QtNative.runAction`, as the 6.11 classes did) or applies the update as the view is attached, the hidden view cannot come about any more.
- **Taps**: Qt's lists close on a press held longer than the double-click interval; Android's own long press in a text comes at
  about 400 ms (from memory of Android's sources, not looked up); a menu opened by a press closes on the release after more than
  6 moves with a button held (`stillAsking()`).
- **Floating windows** (`Qt::Tool`: Styles, Find by Formatting; `floatersInFront()` in `MobileCare.cpp`). `activateWindow()` on the
  main window is `raise()` in Qt for Android, and nothing keeps a tool window before its owner: after the first button it was behind.
  Raising it again gives it no keys (`QAndroidPlatformScreen::topVisibleWindow()` looks at windows, dialogs and popups only); a touch does.
- **The help text** (`QTipLabel`) is an Android view of its own beside the pointer: a press that came down on it went to it, Qt hid it, and
  with the view the way up was gone (the next tap was a move for Qt, and lost as well). `helpTextShows()` (`MobilePen.cpp`) tags the view
  when it comes, `PenActivity.helpTextAside()` makes it invisible before Android looks for the view under a press: too late in C++,
  the rest of a touch goes to the view that took its beginning. This was the cause of the lost pen taps of the runs 51081007657 and
  51098562602 (52 of the pen's 94 faults of the first 14 tablets, and most of the others in their wake), not a dialog that came before the window.
- **A pen's lost way up** (`PointerEvents::up()`) can still happen: `QGuiApplicationPrivate::processTabletEvent()` returns before it notes the
  buttons when the window is blocked by a modal one or gone, and `ACTION_CANCEL` arrives as a press. `penCameDown()` is the time of
  Android's own ACTION_DOWN: the event with this time is a new touch, whatever Qt still believes.
- **Events in the wrong order**: `QPlatformWindow::setVisible()` (and so each window that comes or goes on Android) calls
  `flushWindowSystemEvents()`: what waits is handled in the middle of the event that is on its way. The help text goes at a press, so on a
  busy tablet the way up came before the press ("goes down and does nothing"). `PointerEvents` holds back what comes in at the same level of
  the event loops until the press or move is through; a menu or dialog with a loop of its own gets everything. A release does not hold
  anything back (commands run there, some with `processEvents()` for their Cancel button). Bench, busy and with help texts: 7 faults in 2
  runs before, none after.
- **A crash in `QAndroidPlatformWindow::setVisible()`** (A-P02, A-P07, A-P09, A-P11 of run 51127147146; SIGSEGV in the platform plugin
  under `QWindowPrivate::setVisible`). In 6.12.1 it calls a function of its own after `QPlatformWindow::setVisible()` (seen in the
  library's code; 6.11.2's source does not have it), and that one hands out the waiting events: a press closes the help text,
  `QWindow::event(Close)` destroys the platform window, and the function goes on with it. `PointerEvents::closesTooSoon()` answers a
  close event that comes in the middle of showing the same window with no and closes the window from the event loop. For every window, not
  only the help text. A-I01 provokes it (a press that waits, then `QToolTip::showText()`). To be taken out when Qt has a fix.
- **A popup that has only just come** fills the whole screen for Android, from 0,0, until its first layout: a press or a hovering pointer
  arrives there with local = global (`PointerEvents::meant()`). The press closed all menus, or hit an entry of the new menu.
  A pointer that seems to have jumped far into such a menu while it stands still by the other reckoning is taken the same way.
- **A mouse beside a divider** (`MobileCare.cpp`, `lineNear()`, reach 9 px): a press within that reach went to the line whatever was there.
  Under the divider of a split editor that is the upper third of the lower header. `takesClicks()`: buttons, fields, lists, scroll bars and
  headings keep their press. Fingers were not concerned (they take the line only when they move across it). Checked by A-I01; two of the
  mouse's faults of run 51098562602 (A-X08, A-X13).
- **Submenus from the second one on closed after a second under a pen**: `QMenuSloppyState`'s timer of a menu further up is stopped only by a
  mouse that enters the submenu; here the filter stops it while the pointer is in a menu below (needs `Qt6::WidgetsPrivate`).
- **A pen's slip after a tap in a menu** (`justLifted()`): the hover events after the way up lit the next entry and changed the submenu.
- **A slow mouse click on a list** (`stillAsking()`): Qt lets the release pass for the first 0.3 s of the list only.
- **Beside a hardware keyboard** (the emulator has one, "qwerty") the program does not ask for the on-screen keyboard: A-W02 and A-W04
  tell it that there is none (`noKeyboardAttached()`); without that the Back key in them put the program away.
- **Android's notice "Viewing full screen"** lay over the first full-screen window: `immersive_mode_confirmations` is set at the start.
- **Android's "System UI isn't responding"** lay over everything on one of 16 emulators, and all its cases failed: `close_notice()` in the script.
- **Two hangs of the tests themselves**: the first touch of a slow emulator opened the text's menu, the second ran "Split with Selection as
  Title", whose question nobody answered (`warmUp()`); after View > Small Interface > Small there is no menu bar (`wayTo()` takes the round button).
- **A tap on an emulator** can take half a second and more: with a finger on a text that is Android's own long press; the test repeats it up to
  four times (cs_hands.cpp, and `textMenu()` of A-W05), and only when the tap really lasted 0.4 s and more.
- **Four crashes in the test's own code** (A-P18, A-P19, A-X18, A-X19 of run 51127147146): a chosen command ("Link to Document...") had
  replaced the text area that the test asked for its place afterwards. The place is now taken before the steps are given.
- **U-32** turns the tablet: the main window goes back to the screen's size when it is given another one.
- **The emulator** takes a new size or density of the screen only at the app's start: the case's needs `W` and `D` set them before.
- **A pen over the first of three menus** (`passesOver()`; A-P06 of run 51167148684, seed 974788): Qt's `QMenu::mouseMoveEvent` calls
  `setCurrentAction(nullptr)` on the submenu of the menu the pointer is in, which hides that one's own submenu at once. A mouse comes into a
  submenu from the menu beside it, a pen from any side: "Folder (Cyan)" of Change Icon > More Icons made a duplicate, the first menu's entry
  below it. A pen's move there is not told to the menu; its tap is. Android tells a pen above the glass as a mouse's, so it counts as a pen until a
  mouse presses (`m_pen`). Check: `passOverRound()` in each pen case (fails without this on the bench).
  The same with Qt's timer: a submenu that the pointer has left is closed after a second (`QMenuSloppyState`), and where that second ended while the
  pen was above the first menu, the second and the third one went just before the tap (A-P06 of run 51195132367, 1 of 5 pen cases until then). The
  timer is stopped there, too (`passesAt()`); the check now also waits for more than a second above the first menu.
- **The keys of a floating window** (`PointerEvents::keysTo()`; A-P11 of the same run). `QAndroidPlatformScreen::topVisibleWindowChanged()` gives the
  keys to the front window of the types Window, Popup and Dialog whenever a window comes or goes: a `Qt::Tool` window (Styles, Find by
  Formatting) lost them to the main window with every help text. The Styles window follows the cursor while it is not in use
  (`StylesPanel::setCurrent`), so the chosen row was gone. Qt's own event (reason `ActiveWindowFocusReason`) is turned back to the floating
  window while that is in front of its owner; a tap has another reason, and a window the program activates is in front. Check:
  `stylesRound()` in each pen case (fails without this on the bench, which gives the keys as Android does; not tried without it on a tablet).
- **The first line in sight of a list** (`slipsOnLine()`; A-P01 of the same run, seed 974312: the font above the one meant). For
  `QAbstractItemView::mouseMoveEvent` every move with the button down selects by dragging, and within 16 px of the edge it starts the scrolling
  timer: half a pixel is enough (a pen gives parts of a pixel), after 260 ms the list stood one line further, after 500 ms four to six, and the box
  takes the line below the pen. A pen's or a mouse's move of less than `kLineSlip` (8 px, below Qt's 10 for a drag) is not told to a list; a finger's
  not either once it has pressed. The titles of columns are left out (their edges go by the pixel). Check: `firstLineRound()` in every hand case
  (fails without this on the bench with the pen and the mouse; a finger was never affected). Qt does the same on a computer with a mouse that moves
  a whole pixel; Linux and Windows are not changed.
- **A finger that rolls over the edge of a button** (`rolledOff()`; A-T11 of run 51195132367, **Paste Server Code...** in Options): a fingertip's lift lies
  up to 4 px beside its press. Where a press goes straight to the button that was put right already; on a page that can be scrolled the press waits
  (`Mode::Pending`), and the way up reached the button as it was, beside it. Check: `buttonEdgeRound()` in each finger case (fails without this on the bench).
- **A pen over the arrow of a long list** (`m_onArrow`; A-P02 of run 51195132367, seed 986810: the line above the one meant). The arrow above the list of a
  choice (`QComboBoxPrivateScroller`) scrolls it a tenth of a second after the pointer came to it. A pen that comes down from above passes it: the list
  moved on by a line just before the tap. For a pen the arrow counts after 350 ms (`kArrowMs`). Check: `firstLineRound()` with the pen (fails without this on
  the bench). The same seed showed a second way there: lists go by the pixel here (`ScrollPerPixel`), so the edge often cuts a line, and Qt brings the
  line below the pointer into sight as a whole. A pen's move above a cut line of a choice is not told to the list (`overCutLine()`); a tap on it takes it.
- **A choice's list opens at its chosen line** (A-P13 and A-P15 of run 51227316457, line 0 in sight and not 177). `QComboBox::showPopup()` scrolls the list
  to the view's current line, and Android hands on waiting pen moves in the middle of showing a window: the line that then lay below the pen was lit, and
  so the current one. `PointerEvents::whileListComes()` keeps a move back while the list is being shown. Qt's current line also stays where it was
  lit last when a list is closed without a choice (Qt 6.12.1, seen on Linux too): `MobileCare::atChosen()` sets it at each press. Checks: `firstLineRound()`,
  six openings; on a PC only with waiting moves handed on while the list is shown.
- **The front menu stands last in Qt's list** (A-X15 of run 51227316457, a mouse, 1 of 72 parts). `QGuiApplicationPrivate::popup_list` had the Help menu last
  although "Add-ons and Updates" was open before it, and the front menu had the keys, so that its press did not put it last either: the press on its entry
  went to Help as one beside it, and both closed. Which of Android's words about the keys leads there was not found (one in thousands); the state is made
  by hand in `menuOrderRound()`, where it fails without the correction. `menusInOrder()` puts the front menu last before each pointer event, and takes
  the keys from a menu that is closed.
- **A resting finger asks the thing it is on.** A thing that takes no press (a label, a card) leaves it to its parent, and the touch filter then held the parent
  for the one that was touched: the menu of the synopsis picture did not open. The first one is kept now (`first` in `mouse()`). Checks:
  `menuOrderRound()` (a label with a menu), and the hand's places "(synopsis picture)" and "(comment card)".
- **The words of the on-screen keyboard** (`MobileWords.cpp`; older than this version, in every Android version). Android's keyboard sets a "composing
  region" on the word at the cursor, also on a finished one about a second after a tap. Android's fields only mark it; Qt
  (`QAndroidInputContext::focusObjectStartComposing()`, read in 6.11.2) replaces it in the document by a preedit text and hands it back as a plain
  commit: gone from a save meanwhile, and back with the format of the letter before it, so without bold, comment (with its words) and footnote.
  (A tap on a commented word goes to its comment in the inspector; the keyboard marks such a word when the cursor comes there another way: the
  handle, the arrow keys, a Backspace behind it.)
  Typing also came in without any key: no lock for a shared document, no revision color, no corrections, a link or a comment went on at its end.
  In a field of one line a word counted only when it was finished (`QLineEdit::text()` is without a preedit text).
  `keyboardWord()` takes such an event before the text does: only what differs is typed, as keys, and `QInputMethod::commit()` inside the event tells Qt
  that nothing is held. Qt then keeps the region alone (its own state for a cursor outside the region) and names the place in the text with each change.
  When the text there becomes another one (Undo, a correction of another length, a letter that waits for the lock) `QInputMethod::reset()` lets
  the keyboard read it again; not more often, because a held Backspace may end with it. Checks: v0109c with a stand-in for Qt's part and the keyboard,
  random rounds against a plain string too; A-W07 with the real keyboard. Enter may come as a text of one line break
  (`InputConnection.commitText("\\n")`) and becomes a key here as well: v1000a's round "On-screen keyboard", A-W06.
- **The keyboard lies over the window** (`MobileRoom.cpp`; Android 15 and later, for a program whose target is 35 or higher: ours is 36). Up to
  Android 14 Qt's `SOFT_INPUT_ADJUST_RESIZE` made the window smaller; there it does nothing now (measured on Android 16: the window keeps its
  1280 x 720 with a keyboard of 448). Qt chooses in `QtInputDelegate.updateSoftInputMode()` (read in 6.11.2): a field smaller than the room above the
  keyboard: `ADJUST_PAN`, Android moves the window up for it; a taller one: `ADJUST_RESIZE`, so nothing, and the line at the cursor was behind the
  keyboard. `Room` gives the view that scrolls the text (`TextColumnView`, or the field itself) a lower viewport margin of what the keyboard covers.
  The view's size stays (no change of the least sizes, so the window cannot grow), and what goes by the viewport's height is right by itself. Then
  `QInputMethod::show()` once more: Qt measures the field again and does not move the window for it. Not solved (until 0.113.0, see there): the lower one of two editors
  above each other in a wide window, which is behind the keyboard as a whole. Checks: v0109c (stand-in for the keyboard's place; 7 fail
  without it), A-W07.
- **A list that opens while one writes** (`suggestionList()`, same file; the quick search and a script's list, `QCompleter`). `QAndroidPlatformScreen::topVisibleWindow()`
  gives the focus to the newest window of the types Window, Popup and Dialog; the list became the focus object, takes no text, and Qt closes the keyboard.
  With words that counted only when finished this came late; with letters that count at once it would come after the second one. While the keyboard is
  open the list's `QWindow` gets the type ToolTip (the widget stays a popup, so Qt's own handling of keys and presses goes on), and the list stands above
  the keyboard (looked at again at every Move: `QCompleter` puts an open list below its line again with each letter). Check: A-W07.
- **A window closed while it is being shown** (cause of the crash above): the close was asked for again and again until the showing was through,
  about 190 times in 4 ms (A-P11's log). It is now remembered and done once.
- **Test, not program** (same run). S-T03: the right click on a picture was asked for 1,000 px below the screen, as the text was still being laid out
  when the place was brought into sight: `rightClickChoose()` now goes on until it is in sight. A-T05 and A-T18: a finger's tap of a quarter of a second on
  a selected word became 0.4 to 1.6 s, Android's long press, while the machine drew the word's handles and Android's small menu; the repeat waits
  for that and begins at 350 ms. A-W05: Yellow was compared with the paper of the round's start, which was Yellow already. A-X20 of run 51195132367
  took the progress window "Script Format", which a slow tablet shows for a moment, for a window without a Close button: such windows are now waited for. A-T04 of that
  run hung: a tap that the busy machine made half a second long opened the menu of a place in the window that opens files, which holds the program; the walk
  closes such a menu now.
  A-T24 and A-P24 of run 51227316457: the wait for a progress window ran inside the export's own report of its progress, so the export stood still for
  the two minutes the test waited. A window that holds the program is now looked at again and again, without a wait.
- **The script** tries a damaged download of Android's image again (tablet 12 of the same run had no Android), and asks the check after a case
  once more when it ended by itself, without a crash and without its result (A-P19; the cause of the missing text is not known).
- **Lost words in a joined project** (S-F01 of run 51127147146): a fault of the program on every system, see live-sync.md. The check now names
  the place where the text first differs.

## Android 0.109.1 rc3: the bug-fix run of 2026-12-21 (the user: every open Android row of the 1.0 list)

- **347, Android 17's Memory Limiter** (AOSP's page, read 2026-12-21): the limit is on the UID's cgroup
  (`/sys/fs/cgroup/apps/uid_<uid>/`, `memory.max`; `memory.high` defaults to 90 % of it), the pid cgroups below it; tiers by
  MemTotal in `/system/etc/memory-limiter-config.xml` (shown / not shown, MiB: 16 GB 10240/5120, 12 GB 8192/4096, 8 GB 5120/3072,
  6 GB 4096/2048, 4 GB 2048/1024). `sysmem::limitFromCgroup` walks every level from the process's cgroup up and takes the lowest
  "slows at" (min of `memory.high` and 90 % of `memory.max`), with `apps/uid_<getuid()>` when the process's own path holds none;
  `limitFromConfig` takes 90 % of the tier; `AppLimit::background` (the not-shown tier, else half). `MobileStart.cpp` calls
  `ModelMemory::onPutAway()` after the save when the app goes to the background: above `background` the idle models go
  (`onLowMemoryInBackground`, the one used in the last 30 s stays). Checks: v0106d (`memoryLimit()`). Not tried on an
  Android 17 device or image.
- **386 and 403**: `tools/ci-branch.sh` (Linux's since 0.109.0) writes the runs' output to `ci/android-ci`, `ci/android-suites`,
  `ci/android-st`, `ci/wan-peer` (files over 95 MB are left out and named); the APK is the build run's artifact `android-apk`
  (30 days; 139 MB is over GitHub's 100 MB for a file in git), which the release fetches by the `run=` of the branch's notes.
  A full run writes `FULL` on its branch, a run of named cases adds a line to `RERUNS` (`failed=`, `cases=`, the tree);
  `tools/release-gate.py` opens the release for a full run with no failure, or with each failed case passed again alone on the
  same source tree (the system test's summary has a line "cases failed: ..." since this version). The `untested` input is gone.
  (Since 2026-12-23 the same *software*: a corrected test or a note asks for no complete run and no new APK; `test-suites.md`,
  first section.)
  The old pre-releases (android-ci, android-st, android-suites, android-wan, android-probe, v0.107.0-untested) are the user's to
  delete (U4). Suite relgate.
- **206, 207, 215, 220**: AI Engine 1.3 was in rc2 already (built from Linux's pins in every run, as the pin named a pack of an
  older recipe); `QB_ANDROID_PACKS` now pins `aiengine-arm64-v8a` dfd2d641 (its SHA-256 checked, threads and Vulkan on). The
  x86_64 pack (the emulated tablets) still has no pack of its recipe and is built each time. Suite packpins.
- **401**: Dependabot reads `.github/dependabot.yml` on `main` (the Linux line); the Android line's watch asks OSV about each
  action of its workflows ("GitHub Actions" ecosystem; osv.dev knows GHSA-mrrh-fwg8-r2c3 for tj-actions/changed-files, the
  canary). Suite secwatch.
- **371 (Android's part)**: the official add-ons' systems come from their published releases (`--addon` of `download-page.py`,
  the release's page job lists `addon-*`) and `packaging/builtin-addons.txt` for the app. On 2026-12-21: Transcription Model
  Linux and Windows, Translation Helper Linux and Android. The cards already took each line's newest published release.
  Suite dlpage.
- **291**: no log of v018's one failure was left (each run replaced the pre-release). Android's log is emptied before each
  suite; a failed suite keeps its logcat and pictures in `st-logs.tar.gz` on `ci/android-suites`.
- **34**: the emulated parts are cases of the system test since 0.106.0 (A-I01: Ctrl and Shift clicks, the menu bar under the
  pointer, the pane line, a drag, Back as Escape; A-H02: the pen through Android's stylus events), clean in rc2's runs. The
  German layout of a keyboard: no way to choose it for the emulator's keyboard from a test was found (the test's keys use
  Android's virtual US map); it stays with the user's check on the tablet (U1).
- **345**: done in rc2 (the suites on Android 16, run 50784504470).
- **The combined quick search and two parity fixes** (the user's choice of 2026-12-21, spec
  `/mnt/project-files/quick-search/quick-search-0.110.md`): Linux 0.109.2 rc10's commit af9f0b0 (branch linux/0.109.2) applied as
  it is (src, tests v0109b/v0106b/v0940a, the German .ts, the manuals); the source files were the same as Linux's. The German
  .qm is made with lrelease from this line's .ts (Qt 6.4's lrelease gave rc2's .qm byte for byte). The manuals keep Linux's
  "since 0.109.2" (as rc2 kept Linux's numbers); CHANGES names Android's version. v0109b is in the tablet's suites.
- The German manual's Options > General listed eleven program languages; the Read Aloud part named other languages.
- **The system test on d0d7209** (full run 50886316357: 304 of 308 clean; alone again 50911139162): S-T03 (a right-click on a
  picture, no menu) and S-D01 (the typing gate's p99 at 107 % of the fast limit) passed alone. **S-F08** failed the same 11
  checks twice: Recovery Drafts... did not open on Laptop (the draft's text was in Laptop's folder); the case did not say whether
  the command was offered. With the details of 84d3841 it passed (Laptop counted 1 draft right after the takeover); the step
  now asks for the command for up to 20 s until it is offered and chooses it once. On 4f71b9f (full run 50920559931, tablet 1) it failed
  again: the command was not offered; right after the takeover Laptop had "state Sending, pending 1, drafts 0", later
  "pending 0, drafts 0". A request leaves the outbox without a draft only when the host answers ok (`Outbox::done`), so the
  host seems to have taken a request of Laptop's after the takeover; the case now says whether Laptop's text is in chapter
  one on the host and on Laptop. **Run 50948386603 on f340ae4: merged, not lost**: Laptop's text and Desk's later text are in
  chapter one on the host and on Laptop. Laptop's log: lock granted 02:08:00.7, one save 02:08:06.9 answered ok (seq 1), then only
  Desk's commits (seq 2, 3); no "lock revoked" reached Laptop, so nothing was unsaved there at the takeover and no draft was due.
  The case's premise (Laptop still typing) was not met; the driver now logs its typing (start, end, why) to find out why.
  **The cause** (run 50962192641 on a9ba50e): Desk asked at 03:37:50.0 and clicked Take Over 0.4 s later, with Laptop 9 keys into
  its typing: the asker's bar offered Take Over before the host's answer had come (no waiting time known counted as none left,
  `ClientSession::editWaitMs`), and the host refused it. A program fix (`askToEdit` sets the whole waiting time; live-sync.md). **S-F09** is timing on two emulators: the goal
  "half within 0.5 s" failed in 2 of 3 runs (1 or 2 of 5 words under 0.5 s, all within 1.5 s); once Laptop's SOON got in before
  5 s (no times then; on 84d3841 its keys were handled 1.1 to 1.6 s after Desk's last key, and the token held). On e61d174 (full
  run 50965500786 and alone, 50984738223) the same two: the case timed both from its own side. Each arrival included the case's
  questions to the other tablet, and its "Desk's last key" was when its question found Desk's typing over, which can be seconds
  after the real last key: the steps before (the word count, a picture, NOPE and 2.5 s of waiting) run while Desk types its last
  words. Laptop's SOON then came when Desk had been quiet for 4 s, and its keys were held for the token as `coop::askAgain` means
  them to be. Now S-F09 is timed on the tablets: the driver notes each key's time and when a word first showed in the editor on
  the program's own clock, and the case carries those times over the middle of its question's way there and back (the facts say
  how far off that can be). Desk types " Still" while Laptop types NOPE and " Then" just before the 1 s step, so both steps
  happen while Desk writes or right after; the limits are the same.

## Android 0.109.0: single cases on one tablet (2026-12-21, the user: only the failing cases, no full runs)

- A start by hand takes the input `cases` (one tablet). Runs of the same kind cancel each other (concurrency group android-st or
  android-suites): name all cases of a round in one run. (Since 2026-12-23 they do not: only a new complete run ends the older ones
  of its kind, and `cases` left as it is runs what is open.) Each start of a system run makes the pre-release android-st anew, so an
  earlier run's files are gone from it; its summary stays in the job's log.
- S-F14, C-34 and S-Y04 clean. **S-E04**: underline made off by hand inside an underlining style (a script's Act Heading) came
  back on reading the Markdown form; props::NotUnderline as NotBold (writer: text-decoration:none). v0403 checks it (54 checks).
- **A-I01**: Qt's own drag (QTest on the viewport) selected nothing either, with the press and both moves arriving in place
  (trail "2@33,14 b1 c0/0 | 5@67,14 b1 c4/4 | 5@100,14 b1 c4/4"): Qt turns off TextSelectableByMouse in text edits on Android
  (qtbase, 2014: "Android: Do not enable text selection in QTextEdits by default"). The touch filter turns it on when a text edit
  that can be typed in or selected by keyboard is shown (MobileTouch.cpp). The earlier guess (the input method's composed text)
  was wrong and is gone.

## Android 0.109.0: the run of 2026-12-21 on 1cd9c7b (system 50732420631: 5 not clean, tablets 0, 2 and 4 clean; suites 50732429312: 140 of 140)

- S-F02, S-F13 and the other moved Live Sync cases are clean; S-E04's check afterwards runs now (the browser in front ended).
- **S-F14**: Desk ended (SIGSEGV) right after the share: openProject > liveSyncBegin > ServiceClient::attach waits in an event
  loop with the old project closed, and the driver's socket was served inside it (frames 0 to 3 in the driver's code, named
  from the APK library's exported symbols: `llvm-symbolizer` and `nm -D` on the artifact's APK). MainWindow sets "qbLinking"
  for that moment and the driver waits while it is set (unless a modal window asks). The engine install step is gone: the
  reading began without it once the device's QB_DATA_DIR was right.
- **S-Y04**: a second program ended in `getenv` on Android's RenderThread (EGL's loader) while the program's thread set its
  environment (`setenv` is not safe beside another thread's `getenv`); seen once. Not changed yet.
- **S-E04**: the check afterwards found one item's format runs differ ("--u-" against "----", an underline on a script heading)
  between the case's model and the file reopened; the monkey's last commands are random. Not changed yet.
- **C-34**: stopped at 675 s (the fault sub-run took 548 to 579 s before): its estimate is 300 s now.
- **A-I01**: the press set the cursor (at 4), the moves did not extend it; the case now counts what reached the editor's
  viewport (presses, moves with and without the left button, Qt's event source).

## Android 0.109.0: the run of 2026-12-21 on e327802 (system 50716580535: 4 not clean, tablets 0 and 2 to 5 clean; suites 50716587935: 140 of 140)

- The moved Live Sync cases pass on the full-screen second tablet (S-F01, S-F03, S-F08, S-F13); X-08, S-A09, S-M01, A-M01 and
  A-R02 are clean.
- **S-E04**: the menu monkey opened a web page; Android's browser (org.chromium.webview_shell) sat on top of the app's task and
  got every start of the app ("delivered to currently running top-most instance", the browser named as the activity). The
  script ends such an app before it starts again.
- **S-F14**: on the tablet the AI engine and the voice engine are packages in the app's own folder (addonsRoot is
  AppLocalDataLocation, shared by all of the app's programs); the case installs both from <build>/addons-dist/engines, as A-R02
  does. Before, Play opened File > Options.
- **S-F02**: Desk's Decline was not found at the moment of the click (the bar is built anew while Desk types); the click is
  tried for up to 3 s.
- **A-I01**: the drag is split at the release; the detail says whether the selection was there with the button down.

## Android 0.109.0: the run of 2026-12-21 on d309fb1 (system 50695057092: 13 not clean; tablets 3, 4 and 5 clean)

- The suites did not build: the new held-key check in v0106b had a line break inside a string. Fixed; the suites run again.
- C-34e, S-F04, S-F05, S-F07, S-F10, S-F11 and A-R03 are clean. The second start of a case is seen and stopped (X-08's log
  ends with "!! Android started the app again").
- **Laptop's binder on the second tablet** was hidden by the program's small interface: that tablet had 1,472 x 920 pixels, and
  below 1,920 x 1,080 the program puts the binder into a panel ("qb::MainWindow 1472x840; binder hidden by qb::BinderPanel").
  The second tablet has the first one's screen now. S-F01, S-F02, S-F03, S-F08 and S-F13 all failed on it.
- **X-08**: the second program found the first through the link between running programs (Qt's runtime folder on Android is the
  app's cache, whatever XDG_RUNTIME_DIR says), handed the project to it and ended; the case's kill of that ended program then
  went to process -1, which ends every process of the app, the case too. The program honors XDG_RUNTIME_DIR on Android now
  (ToolHost); killHard, terminate and crashProcess refuse a pid below 2.
- **S-A09**: a part switched off was loaded from the APK's library folder all the same (a program fix in PluginManager).
- **S-F14**: a device's data folder on the tablet is named in its environment (QB_DATA_DIR), as on Windows; the case's own
  would go to every device, and the voice put into the device's folder was "not there".
- S-M01, A-M01 and A-R02 found no test files (a push that did not arrive): the pushes are counted and tried again.
- S-E04's check afterwards still found no process after the task was cleared; the summary now says what Android answered.

## Android 0.109.0: the run of 2026-12-20 on 7d91b94 (system 50674125042: 17 not clean; suites 50674131281: 140 of 140)

- With the freezer off the typing hangs are gone (X-01, X-09, X-11, X-12, S-Y04 clean), and so are tablet 3's busy slots; C-34
  is clean. The freezer's line says "not shown" (the setting's name in `dumpsys activity settings` differs), but the hangs went.
- **A case ran twice**: S-F04, S-F05 and S-F07 found their own projects "already there". Android had started the app again
  after the case's process ended while a program it started was in front, and the app read the same `next-args.txt` again
  (the second run's log replaced the first). A start now takes the arguments (`next-args.used`); a start without new ones
  writes a line into the case's log and ends (tests/android/st_android.cpp).
- **The agent on the second tablet** kept its devices' folders from case to case: the second case of a tablet found "Laptop
  Notes" and the first case's pairing there. A device's folder is new for each case now, and a device of the same name left
  over from a case stopped at its time limit is closed first.
- **Laptop's binder on the second tablet** answered nothing while its editor answered: S-F01's "Laptop chapter two" and with it
  S-F02, S-F03 and S-F08's later steps failed. The cause is not known yet; `show` and `binder` now say why (the windows, the
  binder's size and the hidden widget above it), and `showOn` writes it into the case's log.
- S-E04 (the menu monkey) went through all 2000 entries in 226 s; its check afterwards never ran: Android handed the start to
  the app's empty window (result code 3, no process). The script clears the task and starts again then.
- C-34e's fault sub-run got through 46 of 90 steps in its 10 min (encrypted saves); the sub-run waits up to 30 min now, the
  case's estimate is 480 s.
- S-F10 and S-F11 found two letters swapped at the pen handover ("aLptop", "Te htablet"): a key typed when the lock had come
  but its answer had not reached the editor went in ahead of the waiting keys. A program fix (TextEditor), checked in v0106b.

## Android 0.109.0: the run of 2026-12-20 on 5f3d271 (system 50653320183, suites 50653326788: 140 of 140)

- **Android's freezer of cached apps**: X-01 and X-09 still waited 780 s, and the new watch over the case's thread wrote its
  first line only after 779 s, though it looks every 15 s: the whole process had stood still, the watch thread too, until the
  time limit's stack dump. Android freezes a process with no window in front ten seconds after it went behind: the case's own
  process while a program it started is in front, and a program behind another (which then takes connections in the kernel and
  answers none: Live Sync between two programs on one tablet, the driver's probe "connects"). The script turns the freezer
  off on both tablets (`no_freezer`: `cached_apps_freezer` and `use_freezer`, the framework restarted when it has to) and writes
  its state into the summary.
- A frozen program never ran the save that SIGTERM asks for (the handler only wakes the event loop): tablet 3's cases after C-28
  found "all four slots stayed busy". The handler now also sets an alarm of 30 s, whose own action ends the process.
- The moved Live Sync cases get much further on two tablets: S-F01 pairs, shares and joins (24 checks passed; Laptop's view of
  chapter two failed), S-F03 runs both rounds, S-F09's agent gave no answer (frozen, like the rest).

## Android 0.109.0: the run of 2026-12-20 on 7232d1e (system 50632164371, suites 50632171756)

- **The case's thread stood still, not the sender**: with the sender's log in the app's own storage the second program's sender
  still finished in 64 s (none of its keys over 7 ms) while the case noted "the sender's last line after 782 s"; S-Y04 waited
  out an 80 s wait after 902 s. The case's thread came back exactly when the time limit's stack dump attached to the process:
  it stood in a system call that nothing else ended. The one new process of typing was the stand-in shell (a fork of the case's
  process): it is gone; the case asks the sender itself (`SenderRun`, `senderEnded`, `endSender` in cs_process.cpp). A watch
  thread writes into the case's log where the case's thread waits (`/proc/self/task/<thread>/syscall` and `wchan`) when it has
  not come back to `settle()` for 60 s.
- **C-34 and C-34e were the check's own doing**: the faulted save left the .scrivx as it was (the new title not in it, the binder
  still marked as changed), and reading the disk for the check changed it: the "fresh data folder" (`plat::setDataHome`) set only
  XDG_DATA_HOME, which the tablet's program never reads (it takes QB_DATA_DIR, core/Paths.h), so the reading synced the open
  project's working copy into the .scriv. `dataHome`/`setDataHome` switch QB_DATA_DIR on the tablet as on Windows.
- A plain connection between the two programs on one tablet works both ways (the driver's probe: "connects"); what stops them is
  in Live Sync on one tablet. The cases of two programs run on two tablets now (the section below).
- S-T03 passed.

## Android 0.109.0: Live Sync's cases of two programs on two tablets (2026-12-20)

- Two programs on one tablet never reached each other (the run on 7dae8d4: the right keys, ports and addresses, nothing
  reachable). Since a writer has one Quillbinder on a tablet, and Live Sync between the run's two tablets worked (S-F11), the
  cases of two programs (S-F01, S-F02, S-F03, S-F08, S-F09) run Laptop on the second tablet when the run has one:
  `Fleet::add(name, Fleet::OnPartner)`. Both run Live Sync as installed then (their own port, their discovery); Laptop pairs by
  this tablet's address in the shared Wi-Fi (`Fleet::addressOf`).
- The second tablet's agent holds several devices now; a question names its device ("dev"). A folder there is written with
  "partner:" before its path (`replicaOf`), and the helpers that read folders (`fileBytes`, `rawDoc`, `textOnDisk`,
  `allFilesText`, `snapshotTitlesOf`) ask the agent for it; `start`, `identities`, `pairAll`, `uuidHostedBy` and
  `keepsPaired` go through the agent for a device there.
- Still on one tablet: S-F04, S-F05 and S-F10 (three or four programs, more than the two tablets), S-F07 (the encryption keys
  would have to go to the second tablet too) and X-08 (two programs on one project folder).

## Android 0.109.0: the run of 2026-12-20 on 7dae8d4 (system 50605354393, suites 50605362952: 140 of 140)

- **The second program's typing was never slow**: its sender's own report (logcat, "test key sender") says 492 keys, none over
  7 ms, done 64 s after the start; the case still waited 780 s for the log's last line (X-01; X-10 to X-12: 560 s for 15 s). The
  log lay in the shared folder (Download/qbst, through Android's FUSE), and the sender's closing of it and the case's view of it
  waited all that time. The sender's log and stop file now lie in the app's own storage (`senderFile`, cs_process.cpp), which all
  its processes share; the last line is flushed before the file is closed.
- C-34 and C-34e: the faulted save of the .scrivx said "Cannot write ...Novel.scrivx", yet the .scrivx had changed (+9 bytes)
  and the binder was no longer marked as changed. The detail now shows the file right after the faulted save, after the case
  read the disk, and after the next save, whether the new title is in it, and which files the faults hit.
- Live Sync between programs on one tablet: each program's key print matches the one the case read, the switches and ports are
  right, and still nothing is reachable. The driver's `liveSync` now also tries a plain connection to each other's address and
  to its own port.
- S-T03: no menu, no popup, no modal window after the right-click on a picture (at 9,1990 of a viewport 500x3834); the note now
  lists the menus shown and the place on the screen.
- X-02: "ß" (Alt+S on the virtual keyboard) came out as "s" and "ä" (a dead key first) vanished; the sender leaves out a
  character that needs more than Shift, as one without a key. A-M01: the test's media files are on the tablet now.

## Android 0.109.0: the run of 2026-12-20 on 9bb5c1c (system 50589288188, suites 50589294716: 140 of 140)

- Fixed by the round before: U-30, S-R07, X-03, X-06, S-Y04, S-I03, S-R01, S-D01, S-D01e, S-W11 and S-V05 (the typing gate
  passes again with SwiftShader).
- **Typing into a second program took ten to forty times its time**: 15 s of fast typing took 560 to 655 s (X-10 to X-12), X-01's
  second minute 780 s, while 20 s of slow typing took 21 s and the app's own process kept its pace. Android's injection waited
  for each key to be finished. In a second process the sender's keys now go to the views of that program's own window on its
  activity's thread, without waiting (in order), and the sender's last line comes once that thread has handled them; one key of
  a ticket waits for it. The sender writes how many sends took over 200 ms and how long the window's thread needed (logcat,
  "test key sender").
- **X-17's keys got no ticket**: the driver's older op "key" (a key sequence into the focused widget) stood before the new one of
  the same name. The single key event is "keyEvent" now.
- C-34 and C-34e: after the faulted save of the .scrivx the binder was no longer marked as changed, and the next (full) save
  left the .scrivx as it was. The detail now shows the .scrivx and the mark before the faulted save, after it with its
  message, and after the next save.
- Live Sync between programs on one tablet: the switches arrive (the port is the case's), yet Laptop reaches nothing at
  127.0.0.1 and the other's port. The detail now shows each program's key print beside the one the case read for its id.
- S-F09's words arrived in 33 to 95 ms; Laptop showed no cursor of Desk, whose window was behind Laptop's. The driver's
  `focusEditor` brings the program's window to the front first, as a desktop raises it.
- S-T03: no menu on a right-click on a picture; the case notes what there was instead.

## Android 0.109.0: the run of 2026-12-20 on f214e1f (system 50575422888, suites 50575430664: 140 of 140)

- **swangle_indirect made every frame about ten times as slow** and did not end the stalls: the typing gate's median went from
  3 ms to 28 ms (S-W11, S-V05, S-I03, S-D01, S-D01e and S-R01 failed G7), and S-F07 and S-F09 still stalled, now in
  `dequeueBuffer` (a window that is not shown waits for a free buffer). The tablets draw with `swiftshader_indirect` again;
  `swangle_indirect` is the fallback.
- **Qt's coordinates start below the status bar**: a point aimed by Qt's numbers (xdotool's words, `dragMouse`) landed the
  bar's height too high (U-30's press 24 px above the message line). `mouseScript` and `dragMouse` add where Qt's coordinates
  start on the screen (`qtOriginOnScreen`: Qt's view of the largest window less its place in Qt's numbers). A-I01's points,
  taken from Android's numbers of the view, are unchanged.
- **The app ignored SIGTERM** (the Android crash guard kept the save but never ran it): X-03's program died without saving its
  last key and without a normal end. It saves and ends as on Linux now (`CrashGuardAndroid.cpp`, a pipe from the handler to
  the event loop).
- X-06: Android's record of the planned crash has the crash's second, so its report has the name of the first, which is in the
  case's folder already; the rename onto it failed and G1 found the report. It goes in as `...-android-record.txt`.
- S-R07: the add-ons' `manifest.json` files are on the tablet now (the case makes its package from them: "The package
  description is incomplete").
- Diagnostics: typing notes how the sender ended and after how long (X-01 and X-09 ran out of their time with the keys typed
  and the program idle; the wait ends on the sender's last line too); a key ticket waits 30 s, and every ticket that does not
  go through is noted (X-17's Escape and Ctrl+Shift+F11); the driver's `liveSync` shows the Live Sync switches a program was
  given (S-F01: nothing found, nothing reachable); C-34 shows whether the save after the fault wrote the .scrivx again.
- **Open**: the Live Sync cases between programs on one tablet (S-F01, S-F03, S-F04, S-F05, S-F07, S-F09, S-F10, S-F13), X-10 to
  X-12 and S-Y04, C-34 and C-34e, X-17's keys, S-F11 (clean before; stopped at its last step).

## Android 0.109.0: the runs of 2026-12-20 on f0226ce (system 50561668405, suites 50561676558)

- **The emulator's drawing stalled**: a program's Qt thread waited for good in `eglSwapBuffers` (the emulator's
  `rcCreateSyncKHR`, its log full of "Failed to find ColorBuffer"; X-01, S-F07, earlier S-F03). The system test's tablets draw
  with `-gpu swangle_indirect` now (ANGLE on SwiftShader's Vulkan); `swiftshader_indirect`, which Google calls deprecated and
  unmaintained, is the fallback when a tablet does not start with it (`QB_EMU_GPU` names another).
- **Keys waited on the event loop's own thread**: `TestInput.key`/`keys` blocked their caller until the key was sent, and a key
  Android hands to Qt was taken only once that wait ended (X-17's Escape and Ctrl+Shift+F11 through a second process's driver).
  Keys are tickets now, as the pointer's steps (`keyStart`, `keysStart`, `pointerState`); the caller waits with its event loop
  running (`waitTicket`).
- `programInFront` waits up to 3 s for a window that has the focus, then takes the program the case brought to the front last
  (S-Y04's words went elsewhere).
- X-06: Android's record of the planned crash is waited for before the next start (it came only in the check afterwards, which
  reported the crash, and S-Y04's G1 on the same tablet found that report).
- m10: the clipboard is waited for (Android answers through its own thread, and only to the window that has the focus).
- Diagnostics: the driver's `liveSync` (what a program's Live Sync sees), shown when S-F01's Join a Project lists nothing; U-30
  notes which widget gets its press; S-R07 shows the program's message when the add-on is not installed.
- **Open**: C-34 and C-34e, Scrivener's .scrivx under each fault: the next save without the fault reports success, yet the disk
  lacks the renamed document (`missing Draft[0]/Part 1[1]/Chapter 3[2]/Scene 9 [C34-50]`); S-T03's right-click on a picture; the
  Live Sync cases between programs on one tablet; X-10 to X-12 while both programs write.

## Android 0.109.0: the full system test of 2026-12-20 (run 50547899496): the crash at a second process's end, keys into it

- **The crash at a program's close was the test app's**: `tests/android/childrun.h` had `[[noreturn]]` over `ownSlot()` (meant
  for `end()`), so clang left `qb_android_ending` empty (size 0: its symbol stood on the next function, std::string's reading
  of a stream) and every second process that ended normally jumped there with its exit code as a pointer, SIGSEGV at address 0
  (debuggerd's backtrace in `crash-log.txt`: `qb_android_ending+23` called from `qb_program_main`). The program's own APK never
  calls it (the symbol is weak there). Android's record of each such crash then turned up as a crash report at the next start.
- **Keys and the sender into a second process's window**: Android 16 refused the test app's own injection into another
  process's window too (X-07's Return, X-17's Ctrl+Shift+F11 and Escape, silently in `key()`). Keys, the key sender and the
  pointer now go from the process whose window has the focus (`programInFront`: the driver's `inFront`; `keys`, `key`,
  `startSender`, `senderRunning`, `stopSender`, `pointer`, `pointerState`), and a key Android refuses there goes to that
  window's views (`TestInput.setActivity`, `send`).
- **Two programs started at once**: only the one in front runs its `main()` (the other's Qt thread waited with no work: X-10,
  X-11 "both programs start"); the second starts once the first is up.
- **The model check's service** in the system test app read the script's arguments and ran the case again (S-R07: "its service
  did not start", NUL bytes over `case.log`): `--check-asr-model-service` goes to the program's own main(), as in the suites.
- X-06's planned crash is reported twice on a tablet (the program's own report, then Android's record at the next start): both
  go into the case's folder. The script's loop over the sub-runs' logs used `$v`, which held the check afterwards' state (C-34,
  A-A01, A-R03 and X-16 "ended early").

## Android 0.109.0: the full system test of 2026-12-19 (run 50529780837, 35 failed, one tablet without its list): causes

- **No session markers on a tablet** (`core/CrashGuardAndroid.cpp`): `waitUp`/`waitUpOn` of the X cases waited 60 s for
  `sessions/<pid>.json` at every start (X-01, X-03, X-05, X-06, X-08, X-09, X-11, X-12 "the program starts"; X-02 and X-03 ran out
  of time). A program is up once its driver lists a window of it; the next start's knowledge of a kill is Android's record of
  the end (`plat::endRecorded`, `getHistoricalProcessExitReasons`), which that start notes in `CrashReports/.exits-seen`.
- **Android 16 refuses the app's injected pointer events** (`Instrumentation.sendPointerSync`: SecurityException naming
  INJECT_EVENTS, 100 of them, in the app's own window too; S-I13, U-30, A-I01, X-17, X-18). The pointer's steps now go to the
  views of the window in front, in the process that shows it (`TestInput.pointerStart`: `dispatchTouchEvent` for down, move and
  up, `dispatchGenericMotionEvent` for hover and wheel, in the window's coordinates, on its activity's thread); a second
  process's driver starts them (`pointer`, `pointerState`), and the case waits while its own event loop runs. Keys still go
  through Android's dispatcher; one it refuses while the launcher holds the focus for a moment is sent again for up to 2 s
  (X-07's Return, A-I01's Escape, S-W17's sender).
- **Program crashes at a program's close**: SIGSEGV (address 0) on Qt's main thread of a second process in S-F06, S-F07, S-F11,
  S-F14, X-17 and X-18 (Android's record: reason 5); the backtraces were not kept. `android-system-test.sh` now keeps the crash
  buffer of each case (`crash-log.txt`, debuggerd's lines) and the sub-runs' logs (`variant-<name>.log`). (The cause: the section
  above.)
- **Cases that were wrong on the tablet**: S-R06 and S-R07 need Speech Transcription installed ("S": a part of the APK, not a
  plug-in of the build's folder); A-W01 measured the editor while the project showed a folder's corkboard; S-I12 expected a
  refusal for programs known by their first bytes on shared storage, where no file carries the right to run (the program asks
  there, `ui/LinkOpen.cpp`; checked now in the app's own folder too); S-F06 read `/proc/net`, which Android 10 and later close to
  apps (a port is asked by connecting to it); X-05's unknown option ends the program by `exit()`, which never wrote its slot's
  exit code (`childrun.cpp` writes 1 then); A-R02 found no `jfk.wav` (the script puts it into `<build>/tool-plugins/speech/samples`);
  S-E04 takes about 2.5 s a step on the emulator (its full time 2000 s).
- **Open**: Live Sync between two programs on one tablet (S-F01 listing, S-F05 the registry's folder, S-F08 and S-F02 Take Over,
  S-F09 Co-Op, S-F03 and S-F13 time), S-A09's first start, C-34e's Scrivener file under faults, S-Y04, and the tablet that gave no
  list (shard 3, 51 cases not run): the next run's logs.

## Android 0.109.0: the full-version APK and the release of the tested APK (items 354, 355 and 404, 2026-12-19)

- 0.109 is the last version with new functions before 1.0, so these items are in it. `android-ci.sh` copies the three engine
  packages (`$OUT/addons/<id>-android-<abi>.qbpkg`) into `android-package/assets/full-addons/` before the APK is packed, and
  its APK check fails when one is missing (only when the engines were built, `QB_AI_ENGINE_DIR`). The app installs them at the
  first start of a version (`qb::mobile::installFullAddons`, `Unsigned::AllowAll`: the APK's signature covers them).
- **Install the Engine** (`AiDownloads::installEngine`) takes `assets:/full-addons/<engineAsset>` when it is there: copied into
  its private folder, installed as an unsigned add-on (`Unsigned::AllowAddons`; engines are no built-in parts), no request. Test
  builds: `QB_AI_ENGINE_BUNDLED` names a folder in its place; `QB_AI_ENGINE_SOURCE` comes first (v0100o, v0990h keep downloading).
- `android.yml` has the input `release`: the arm64 build with `QB_ANDROID_RELEASE=1`, the version name and label as the
  release's job "version" names them, the build number `github.run_number` (219 on 2026-12-19; the version code allows 0 to
  999); its notes on `android-ci` say `release=yes`. The emulator's x86_64 build stays the trial app.
- `release-android.yml`'s job "build" builds nothing: it takes that APK from `android-ci` when the notes say `status=done
  result=ok release=yes`, the emulator "started, ran through all steps" (and API 28 did not fail), the commit's tree is HEAD's,
  and the file's SHA-256 is the one the build wrote in `summary.txt`. The job "sign-packages" is gone, and so are the engine
  rows of the release text; the update file's check refuses an engine in Android's block, and `tools/update-feed.py` no longer
  carries the old block's engines over (the rc2 block named them).
- Order for a release: suites and system test on the tree, then `android.yml` with `release` on the same tree, then
  `release-android.yml`.

## Android 0.109.0: the suites' 25 failures (2026-12-19, run 50510535216): causes and fixes

- **Program**: video pictures were black for H.264 and VP9: Qt's FFmpeg backend gave MediaCodec an output surface, so the
  frames were GL textures that `QtPlayer.cpp`'s QPainter view cannot draw (MPEG-4, decoded by FFmpeg itself, showed);
  `MediaEngine.cpp` sets `QT_FFMPEG_DECODING_HW_DEVICE_TYPES=none` on Android (MediaCodec then decodes into memory), and an
  unknown saved backend falls back to the first available. libqbwan panicked in a worker ("android context was not
  initialized", n0-dns-resolver and netdev use ndk-context): `qbwan_android_init(vm, appContext)`, called by `WanEngine`
  after loading (not in the API table). The release's page job lacked item 403's `select(.prerelease | not)`.
- **The suites' parent and children**: a second process takes `QB_DATA_DIR` from `XDG_DATA_HOME`
  (`tests/android/childrun.cpp` adoptHome), the suite itself does not (Android's data folder ignores XDG): v0903, audit1 and
  v019 set `QB_DATA_DIR` themselves. Python and git run on the test machine (`qbtest::ToolProcess`; git through
  `python3 -c`, the bridge copies the repository): v0902, v0904, v0913. A top-level widget fills the tablet's screen:
  v0100e and v0930 use a host widget or look inside the main window; v0106b compares with the rows the wide window showed.
- **Android's own design, checked as such**: the crash report (header, recent actions, library + offset; no snapshot, no
  session markers, no SIGTERM save), one decoding way, the View choice (`smallui::kKeyChoice`) in profiles, no Keep hosting,
  no program updates from packages ("new APK"), the engine's library names (`libqbai.so`, `libonnxruntime.so`). Desktop
  cases are SKIP lines: m10's second process and command line, m11's run without a sound server.
- **The emulated tablet's microphone**: `android-tests.sh` starts PulseAudio with a null sink (its monitor is the default
  source), starts the emulator without `-no-audio`, and grants `RECORD_AUDIO` and `POST_NOTIFICATIONS` after `pm clear`.
  v061's recordings from a WAV file failed for the permission alone (`startRecordOnly` asks for the microphone first).
- **The system test's app ended at its start** (run 50521679009, every shard: "did not give its list of cases"): a process
  forked by `std::system("rm -rf ...")` in `qbchild::startServer` crashed, then the app was gone. The folder is now removed
  with `QDir::removeRecursively`; `android-system-test.sh` keeps `logcat -b crash` (`st-logcat-crash.txt`) when the list fails.
- **WanEngine.cpp did not compile** (run 50526061294): Qt 6.12's `QAndroidApplication::context()` is a typed `JObject<ContextTag>`;
  wrapped in `QJniObject(...)` before `callObjectMethod`, as JoinLinks.cpp does.
- **The model check's service in the suites' app** (v0100g, 19 failures, a log that began with NUL bytes): `ModelCheckService`
  starts the app's main in `:modelcheck`; the suites' launcher ran next-args.txt's suite there a second time. The launcher hands
  `--check-asr-model-service` to the program's main now, and the request carries `QB_AI_ENGINE_LIB` and `QB_DATA_DIR` of a test
  build (`TranscriptionModel.cpp`, set again in `AsrCheck.cpp` under `QB_TEST_SWITCHES`), since the service's process starts with
  the app's own environment.
- **v0990m**: whisper.cpp's `samples/jfk.wav` at the engine's commit is put into `<build>/tool-plugins/speech/samples`; an add-on
  that needs a newer program is not offered with a program update on a tablet (the app comes as a new APK).
- **Run 50529774147 (df1a0f8): 7 suites left.** `QFile::moveToTrash` always fails on Android: Speech Transcription's Delete and
  its "delete the recording" option use `QFile::remove` now (one question that says so). `MindMapView::setZoom` widens the scene
  rect to where the view must go for its anchor (the scroll bars were at their end near the board's edge). The release signs
  no package any more: v0700 and v0913 check that the release key is in `sign-checksums` only and that no add-on key reaches the
  release. v0913 makes the other author's repository in one bridge call (git's words in the detail when it fails). v0650: the
  scratch pad is a library in the APK, not a package. v0401: on the tablet DejaVu Sans holds its Condensed design (no
  fontconfig), which the separation splits off; Liberation Serif is the one-design family. v019: no watchdog on a tablet.
- **No shell at the test apps' start**: three suites of run 50529774147 wrote nothing in 600 s (the Qt thread asleep in main) and
  one system test tablet ended after a second without its list: processes forked by `std::system()` at the start hang or crash now
  and then. The launcher copies the build folder with Qt (`fillBuildFolder`), `startServer` clears its folder with QDir; the system
  test asks for its list once more when the first start gives none. The emulator runs with `-no-audio` again (the PulseAudio
  of the runner did not start, and the suites' recordings come from sound files: they needed only `RECORD_AUDIO`).

## Android 0.109.0 rc2: the check run (2026-12-19, run 50510535216 on 7d23f9c): 25 of 140 fail, none that passed before

- Pass now: v0100s, v0100k, v0100l, storyarc, w4c, v0106a, v017, v0930e, v0403 (ran this time), v0650's manual check, m10's
  Project menu; m13, v0100o, v0950d, v018 (items 245, 357, 291) still pass.
- v0100g, v0990m, v0990b and v061 found their tool now and went further, to `dynamic_cast<tools::ToolInterface *>(tool)`, which finds
  nothing on Android either (v0100g then called `run()` on it and aborted, rc=134): now `qobject_cast`, as the program
  (Q_DECLARE_INTERFACE compares the interface's name); not yet run on a tablet.
- Left (the tablet's environment, item 340): the recordings of v0100p and v061 (0 bytes from the emulated microphone), m10's second
  processes and command line, v019, v0913, v0990h, v0650's program updates, v0903, audit1, v0990n, m14, ls9, m11, v0930, v0902,
  v0904, v0990l, wan1, v0401, v0100e (`cmake` on the tablet), v0106b; v0100h (`tools/release-notes.py`, a question for the user).

## Android 0.109.0 rc2: the first suites run of the branch (2026-12-19, run 50499602056 on d766647)

- **Done on 5 of 6 tablets:** m13, v0100o, v018 pass (items 245, 291; v0950d of 357 passed in the cancelled run 50493956414);
  24 suites failed. Sorted:
  - **wrong on the tablet, fixed:** v0100s, v0100k, v0100l (counts of eleven languages; the Linux line's lines of 0.108.0),
    storyarc, v0100g, v0100p, v061, v0990b, v0990m, w4c (`dynamic_cast<QObject *>(t)` on a tool finds nothing across a plug-in's
    library on Android, where type information is compared by address; the program uses `PluginManager::toolObject`, the suites
    now too), v0106a (the Windows resource list; now the app's own `:/welcome/...`), v017 (the developer guide's self-test, a
    computer's), and after tablet 1: v0930e (the Quick Start's AppImage name) and v0650's manual check
    (`SHA256SUMS-android.txt.sig`, the Android release's name).
  - **caused by this branch, fixed:** m10's "Text Statistics follows Project Statistics": the Story Arc Analyzer, new in the APK,
    loads before it (one folder, name order); `MainWindowBars.cpp` puts `tool:text-statistics.show` first among the Project
    menu's tools.
  - **the Linux line's tool, a question for the user:** v0100h's release text check (and v0904's download and release texts) run
    `tools/release-notes.py`, the Linux and Windows release text, which the Android release does not use.
  - **tablet 1 (v0950d of item 357 passes):** v0403, v0990b and v0100g ran into the 600 s limit with empty logs and the app idle in
    its Java loop (no suite started; they ran in run 50493956414, v0403 in 28 s): the runner's start, to be seen in the next run.
  - **the tablet's environment, item 340 (not caused here as far as checked):** v0650's and v0913's program updates (refused on
    a tablet since 0.106.0), v0902 (the download page through the bridge), v0990l (the small interface in a profile), ls9, v0930, v0100e (`cmake` on the tablet), v0904's page
    (the bridge ran download-page.py with rc 0, the page did not come back; the tool writes it on a PC), m10's second
    processes and `--scratch-pad`/`--tool`, v019 (the crash report's child process), v0913 and v0990h (a program update or an
    unsigned engine on the tablet), v0903 and audit1 (a full disk through the fault shim), v0990n (a model loaded twice), m14,
    wan1 (libqbwan mapped while WAN is off), v0401 (a font family), v0106b (rows when wide again), v0100l's speech part.

## Android 0.109.0 rc2: the build file, and a configure without the tablet (2026-12-19)

- The fast build of 2c70109 (run 50491253980) ended "configure failed": two comments of `CMakeLists.txt` had lost their first
  words in stage 3 (lines 241 and 339). The job itself is green when configure fails; the result is in the notes of `android-ci`
  (`result=`, `errors.txt`), so read those, not the job's colour.
- **Every build file parses** when run as a script (`cd /tmp && cmake -P <file>`: CMake reads the whole file before it runs a
  command, so a parse error comes first). A configure on a PC with Ubuntu's Qt 6.4 and `-DANDROID=ON` gets through the whole
  script (and the suites' with `-DQB_ANDROID_SUITES=ON`, 140 suites) once the Qt version check is switched off, Qt's
  `qt6_android_apply_arch_suffix` is stubbed and `qb_test_package` returns at once; what stops it then (Qt 6.4's private headers,
  `qbcore` with and without WHOLE_ARCHIVE in `qbsuitebase`) stops `android/main` 414871c7 the same way, which built on GitHub.
- **The resources** (`set(QB_RESOURCES_QRC ${CMAKE_BINARY_DIR}/resources-android.qrc)`) were lost in stage 3 as well: the program
  and the suites' app had no resources at all (run 50493954094: the APK started and "ran through all steps", but its buttons had
  no icons; the suites run 50493956414 failed in v050's license list, v0930e's manual, v0650, v0104a's legal texts and more, and
  was cancelled). The line is back, with a FATAL_ERROR when the list is missing. The start test does not look at icons: a green
  start test is no proof that the resources are inside.
- **The suites' result and the release** (the user, 2026-12-19): a suites run started by hand wrote `android-st` (the workflow's
  `REL` was `android-suites` only for a push), while `release-android.yml`'s gate reads `android-suites`. The build job's plan
  step now sets `REL=android-suites` for a start by hand with "kind: suites", hands it on as the output `rel` (job env of
  `cases` and `finish`) and to its own later steps as `REL_RUN` (a name of its own: whether `GITHUB_ENV` overrides a
  workflow-level `env` of the same name was not certain). Since d568bfc's successor, the kind is an input of the start by hand
  (`kind: suites | system`), written into the run file in all three jobs (as a work branch's push did): the committed run file no
  longer decides, so the suites and the system test run on one source tree, and each kind has its own queue. v050 checks it.

## Android 0.109.0 rc2: the leftover Linux code out (2026-12-19, the user's word)

- **Gone:** `src/ui/AppMenuEntry.*` (the desktop's menu entry, Help's hidden "integrate", the first start's question about it:
  `FirstStartDialog` keeps the backups and the check for updates, `main.cpp` carries out only the latter), `src/core/Uninstall.*`
  and `src/ui/UninstallDialog.*` (Help > Uninstall, unreachable on the tablet; item 381's own-files part with it, so its handover
  entry left too), and in `UpdateChecker` `ownAppImage`, `replaceOwnFile`, `setupArguments`, `startSetup` with the AppImage and
  setup branches of the window, the download and the result box: `installNext` opens the APK's download, installs add-ons and
  passes over any other kind. `core/UpdateCheck.*` still reads every system's block of the shared update file (the suites feed
  it Linux and Windows blocks). Left: `livesync::prepareForSetup`, `MainWindow::closeThenExit` and `updates::setupDownloadDir`
  are no longer called from the update window.
- **Suites:** v0940b (no "integrate", Help without "Application Menu", the first start's page without the question), v0104a (no
  Uninstall: source check), v0106w (319 skipped, its dead Linux part gone), v0108b (381 gone), v0990g and m10 (no "integrate"),
  ls3 (three table rows), w3 (the update window has no AppImage or setup paths), the system test's monkey list. The Linux halves
  that stage 3 left after an early `return` in these places are gone with them.
- **Checked:** a syntax-only compile against Ubuntu's Qt 6.4 of every changed file gives the same messages as before the change
  (all from the older Qt); the real check is the next build. The German texts of the removed strings stay in
  `translations/quillbinder_de.ts` until lupdate marks them (before the release, with the text scripts).

## Android 0.109.0 rc2: item 370, the APK's own security watch and license script (2026-12-19)

- **`tools/security-watch.json`** names only what the APK carries, each part by its use there: whisper.cpp 1.9.5 and
  "ggml (in whisper.cpp)" are out (Speech Transcription runs on the AI engine package's whisper.cpp 1.9.6; 1.9.5 of
  `tools/get-whisper.sh` is only `models-6.yml`'s command line on the build machine), espeak-ng is out (libqbvoice took the
  place of Kokoro in 0.106.0, item 199), `qtwayland` left Qt's modules (the filter of Qt's list of known flaws); the other
  modules stay, since a module too many only reports more. ONNX Runtime keeps its Maven coordinate
  `com.microsoft.onnxruntime:onnxruntime` (the same versions as the Android AAR). secwatch checks that no part's use or note
  and no handled finding names another system's build.
- **`packaging/android/collect-licenses-android.py <extra> [<list folder>]`**: the committed list is its base; every entry
  whose text it does not make (`MADE_HERE`) is kept with its text, the rest (forkfd, libtiff, Qt Multimedia's parts, FFmpeg,
  OpenSSL, libc++, AndroidX, Kotlin, Guava) is made anew from `<extra>` and checked against Qt's SBOM as before; an entry
  that names a `.dll`, `.exe`, the AppImage or Windows stops it. A kept part that changes (another Qt version, a dictionary)
  is changed in `index.json` and its text by hand. secwatch runs it on a copy with stand-in texts.
- **README and THIRD-PARTY.md** (item 356): Android alone. The README's download table has the tablet's line with this
  version's APK (`v<version>-android-<label>/Quillbinder-<version>-<label>-android-arm64.apk`, which v050 checks; the link
  works once the release is out), "all files of this version" links the Android release's tag (it is never "Latest"), and
  item 385's sentence on sharing a project is there (v0604 checks it and the tablet's line). THIRD-PARTY.md's table was made
  from `resources/licenses-android` and the Android scripts (no `packaging/linux/licenses` paths any more; the texts are
  `resources/licenses-android/texts/*`); it adds Translation Helper's CTranslate2, Ruy and SentencePiece, which the old
  table did not name. No store texts exist for Android.
- **`release-android.yml`** (the user's decision of 2026-12-19: Linux is the master line, Android follows, started by hand):
  "version" no longer looks for a published Linux release of the same first two numbers (the output `linux-tag` is gone);
  the release text says when a tablet and a computer share a project instead of linking that release; the download page's
  job still builds the shared page around the newest Linux release (item 371) and stops with a message when there is none.
  The update file's check that Linux's block is there stays (it keeps an Android release from dropping Linux's updates).
  v050 checks it. Not changed: `tools/release-notes.py` (the Linux and Windows release text, unused by the Android
  release; the suites v060, v0100h and v0904 read it).

## Android 0.109.0 rc2: stage 3b of item 369, the rest of Linux out (2026-12-19)

- **Official add-on entries** (`official-addons/*.json`, `tools/addon-entry.py`): the Android build is the entry's top level
  (`commit`, `reviewed`, `folder`, `build` with `toolchainLibraries`); an entry with a `windows` or `android` block (the
  former form) and a build with Ubuntu `packages`, `systemLibraries` or `redistributables` are refused; `--android` is still
  taken (the workflow passes it) and changes nothing, `--windows` is refused. The tag stays `addon-<id>-<version>-android`,
  which keeps the Android releases apart from the Linux and Windows ones of the same add-on in this repository. The
  pinned commits (99439897 for Translation Helper 1.6, a97a76a7 for Transcription Model 1.0) are the ones of the former
  "android" blocks. `tools/download-page.py` lists this line's official add-ons "for Android" (item 371 joins the lines).
- **`addons/transcription-model/make-addon.sh`**: Android only; it passes `--runtime` to `tools/make-package.py` (which
  refuses an Android package with a library without it, audit ANDROIDPKG-7) and no longer stops under `pipefail` when
  only one of its two library places has the file (`ls a b | head`).
- **System test X-17, X-18**: they ran on the tablet already (Android 0.106.0, item 343, `TestInput.java`); the Linux half
  of `wl_fake_input.cpp` (KWin's fake input) and the KWin/Windows branches of the two cases are gone.
- **One license list**: `resources/licenses` (the AppImage's) is gone and `tools/gen-resources.py` lists no license folder
  in `resources/resources.qrc`; the APK takes `resources/licenses-android` under `:/licenses/` through
  `packaging/android/android-resources.py`, as before. `tools/security-watch.json` has no "ubuntu" block, no Ubuntu
  canary and no "zlib" (in Qt's Linux build; the APK uses Android's libz, `collect-licenses-android.py`); its "licenses"
  pins are checked against `resources/licenses-android/index.json`; `tools/security-watch.py` takes a list without an
  "ubuntu" block (it stopped with a KeyError). The watch's other parts and texts are item 370's (each line's own watch):
  several still named Linux's builds (FFmpeg, whisper.cpp, the AI engine pack, espeak-ng, PDFium), with pins to
  `tools/get-*.sh`; `packaging/android/collect-licenses-android.py` read `resources/licenses-windows`, which left
  with stage 2 (both settled by item 370, the section above).
- **Desktop programs**: `fontinstall::openFontManager()`/`fontManagerCommand()` and the action `fontManager` are gone;
  `ScreenGrab` reads the screen with Qt only (no Spectacle, no `QB_NO_SPECTACLE`), its message says "This tablet does
  not let the scratch pad read the screen ..." (German in `translations/quillbinder_de.ts`, `.qm` made with lrelease,
  byte for byte as before for the unchanged entries). m13 checks both. Still compiled but never shown on a tablet then: the
  application menu entry (`AppMenuEntry`, Help's hidden "integrate"), Help > Uninstall's code, the AppImage and setup
  paths of `UpdateChecker` (all gone since, the section above); the LibreOffice choice of File > Options > Sharing > Conversion stays (it falls back to the
  add-on's reader; hiding it touches the settings search, `v0950c`).

## Android 0.106.0 rc2: second processes, file faults, input and Android 16 on the test tablets (2026-12-15)

- **Second processes of the test apps** (`tests/android/childrun.h`, `childlauncher.cpp`, `java/ChildActivity*.java`,
  `TestPackage.cmake`): Android starts no program of an app's own files, so a test's `QProcess` of "the program" starts
  `libqbchild.so`, a small program in the app's library folder (the libraries extracted at the install:
  `android:extractNativeLibs`, else Android keeps them inside the APK and nothing can be started or opened by path). The launcher
  takes a free slot (1 to 4), writes its environment and arguments to `files/qbchild/child-<n>/args.txt` and asks the app's first
  process (a thread polling `start-<n>`) to start `ChildActivity<n>` in the process `:child<n>`; that process reads the slot,
  sends its output to the slot's files, which the launcher passes on, and its exit code to `rc`. Signals to the launcher reach
  the child; a crash of the child ends the launcher by SIGKILL. `plat::pidOf` gives the child's real pid (the launcher's pid is
  what `QProcess` knows). A child with another `HOME` takes it as its data and settings folders (`QB_DATA_DIR`, `QSettings`).
- **File faults** (`tests/crashsafe/faultinject_android.cpp`, `tests/android/plthook.cpp`, `faultshim_android.cpp`): no
  `LD_PRELOAD` for an app: the fault rules go into the call tables (PLT/GOT) of the app's own libraries at the start, the
  checked forms of bionic's FORTIFY included (`__write_chk`, `__openat_2` ...); the rule "disk" stands in for a small disk.
- **Keys and the pointer** (`tests/android/java/TestInput.java`): through Android's input path into the app's own windows
  (`Instrumentation`, from a worker thread); a mouse's button press cannot carry its action button (not public), so the buttons
  held go with every event. **The window's facts** (`TestWindow.java`, A-W01): the bars' insets and Qt's view on the screen.
- **Outside steps** (`android-system-test.sh`): `rotate <n>` (the user rotation, locked), `size <w>x<h>` / `size reset` (the
  display's size: split screen and free windows give any size on Android 16 tablets; the emulator has no free windows).
- **Android 16 ends an app badly at exit**: the libraries' own ends ran while the drawing thread waited (FORTIFY abort in
  libhwui): the program and the test apps end with `_exit` after everything is saved (`src/main.cpp`; a test app's second
  process gives its exit code to its slot first, `qb_android_ending`).
- **Android versions** (`packaging/android/system-test-run.txt`, `apis:`): each version gets its tablets; Android 9's storage
  permissions are granted by the script; the release needs a full system test on API 36.
- **Real models** (A-R02, item 162): the test build makes this processor's engine packages; the script fetches Whisper and
  Pocket TTS (SHA-256 of `resources/ai/models.json`) and puts both on the tablet.

## 1.0, N4: the tablet runner and the emulator's graphics (2026-12-07)

- **A suite's start that the emulator's graphics end**: Android once aborted the suites' app in its RenderThread with
  "gralloc-mapper is missing" while Qt was still starting (mmfmt in the run of ba69a74, no line of the suite, 34 s). That is
  the emulator, not the program: `android-tests.sh` starts such a suite once more (only when the app ended without a result,
  its log has no check and the logcat names this abort), keeps the first logcat as `<suite>-logcat-1.txt` and says so in the
  summary. Any other end without a result, and a second abort, count as they are.
- **A check that answers a message box after a fixed time** can miss the box on the emulated tablet, which is about 3.5
  times slower than Linux (`v021`'s second box, `v0930c`'s report in N4's rounds): such a check answers the box when it
  opens (`v0930c`'s `whenModal`, `v021`'s `answerBoxes`), up to 20 s times `QB_ST_TIME_FACTOR`.

## 1.0, F1: the suites and the system test on the tablets, the model check's service (2026-12-06)

- **One copy per suite library**: on the tablet each suite is a shared library of the launcher app, so an inline function's
  static, a `static inline` member or a header-only class's type information exists once per library. Found: the project's
  switches, the failure kind's slot, `DocumentStore::s_hold`, `pluralLanguage()` (moved into .cpp files), and the cast from a
  tool's interface to its QObject (`dynamic_cast<QObject *>` fails across the libraries; the program and the system test take
  the object the plug-in loader gave: `PluginManager::toolObject`, `cs::toolObjectOf`).
- **What the emulator differs in**: the system locale is en_US (US Letter, inches: m6 stands in Germany's through a
  `QSystemLocale` of its own, a private Qt header); a point is fewer pixels than at 96 dpi; the window fills the screen
  (1,920 x 1,200: a layout keeps the window's normal size; an upright window is the screen turned with
  `Activity.setRequestedOrientation`, `cs::plat::turnScreen`, which the emulator follows); a drag is not driven by a test's
  mouse events (v020's list, v0402's selection: the latter is the user's check with a real mouse, item 34); an app sees no
  process of another app (`/proc` and `kill(pid, 0)`), and its own process is "ours" for the lock's rule (C-31 takes a stand-in);
  no Python, bash, openssl or second process of the program (Android forms skip those parts with the reason); Android's
  clipboard keeps text and HTML only (the program keeps its own last copy, `ui/OwnClipboard.h`, for the editor and the mind map).
- **Qt Multimedia in the test apps**: Speech Transcription's part needs it; without the link it was installed but not loaded.
- **The model check's service** (item 161): `ModelCheckService` (a `QtService`, `android:process=":modelcheck"`, the program's
  library, the argument `--check-asr-model-service`); `main()` handles the argument first, reads `asr-check/request.json` in
  the app's data folder, writes `pid`, runs the check, writes `result.json` and ends with `_Exit`. The add-on starts it through
  JNI (an older APK without the class answers false and the add-on says that it needs a newer version), polls the folder every
  300 ms, and counts a process that is gone without a result as a crash (`Check::serviceState`, v0100x on every system). Not
  run on an emulator yet: the add-on's check needs a model file, which is item 162's real-model checks.
- **Timing on the emulator**: v0605's gates take `QB_ST_TIME_FACTOR`; v0641 has twice the suite time; S-D05's ramp counts only
  lost keys at its first speed (the emulator keeps pace up to 120 to 200 WPM).
- **Seven new A- cases** (item 159, `tests/crashsafe/cs_android2.cpp`): A-U01, A-E01, A-M01, A-R01, A-S01, A-H02, A-C01. Two new
  needs of the tablet script: **O** (the case writes `outside-<n>.txt`, one step a line: `input <arguments>` for Android's
  `input` command, letters, digits and spaces only; `sleep <s>`, at most 60; `wake`, the screen on and `wm dismiss-keyguard`;
  `crash`, `am crash` of the package; the script answers `outside-<n>.done`, and every adb call there reads `/dev/null`) and
  **C** (the case writes `crash-now`, "native <pid>" or "java <pid>", before it ends by a crash: the end counts as planned; the
  check afterwards installs the crash guard first, so that it reads Android's record as the next start does, then
  `plannedCrashChecks` takes the one report of that process out of G1 after checking it and Help > Crash Reports).
  After a planned end the script waits up to 20 s for Android's record of that process (`dumpsys activity exit-info`) before
  the check afterwards, and writes what it saw into `st-outside.log`: once (android-st/f1-159c) A-C01@java found no report
  of its Java crash. The app now remembers the ends it has looked at by process and time (`.exits-seen`, one key a line;
  `crash::newExitRecords`, checked in v019) instead of the newest time: a native crash's record can come in after the next
  start, with an earlier time than that start's own end, and was skipped for good (that run's java start wrote the report
  of the native case's crash, which its own check had not seen yet). Then f1-159d showed what happened to the Java crash:
  after `am crash` the app was held, and about 15 s later Android ended it for "excessive binder traffic during cached"
  (reason 9), so no crash was recorded and rightly no report was written (f1-159b, with the same order and timing, had
  passed). A case with need C now runs with `settings put global hide_error_dialogs 1` (taken away after its check
  afterwards): Android then shows no crash message for the app to wait for (from memory of Android's sources, not checked
  there: the crashing app waits in `handleApplicationCrash` until a shown message is answered). An app still there 4 s
  after the crash step gets a screenshot (`st-shots/crash-alive-<case>.png`), and the crash step writes Android's crash
  lines of all logs (`logcat -b all`) into `st-outside.log`. With it (f1-159e) the Java crash ended the app at once with
  reason 4, and the next start's new line "crash guard: Android's record of the last ends: n, new: ..." named it. (The
  sub-run starts without the app's data, so its first start takes every end of the list for new; the check afterwards
  counts only the ends since the case's start.)
  A-H02 sends Android's own stylus events (`input stylus swipe`, through `PenActivity`) and a finger's (`input touchscreen
  swipe`) at the canvas's place in physical pixels. A-S01 records a 60 s file in real time (`QB_SPEECH_FAST` unset) and
  switches the screen off for 15 s: Qt stops the window thread's event loop while the app is away (`android.app.background_running`
  is not set for the activity; Qt's documentation warns that drawing after `ApplicationSuspended` may crash with it set), and the
  first run found 8.5 s recorded in 23.6 s. Record only now runs in a thread of its own (`Recorder` in the speech engine:
  `QAudioSource` or the test's file feed, the WAV writer, the microphone watch), started and ended with blocking calls, its
  level and its own end sent back queued; v0100p checks on every system that a recording goes on while the window's thread
  sleeps. A-R01 checks the way to the engine only (no engine on the emulator); the reading on the processor is item 162 (F2).
  U-23 is on the platform list (its text is the fake engine's reading of the build's own test recording: item 162).
- **Qt's media back end on Android** (A-M01): `QtPlayer::start` looked for `multimedia/libffmpegmediaplugin.so` in the library
  paths; Qt for Android keeps its plug-ins flat in the app's library folder as `libplugins_multimedia_ffmpegmediaplugin_<ABI>.so`,
  so audio and video never played on a tablet ("Qt's ffmpeg backend is missing"). It now looks for that name in the library
  paths and in `ApplicationInfo.nativeLibraryDir`. The system test builds Media Playback's part (`QB_BUILD_MEDIA_PLUGIN=ON`,
  `android-media.sh` into `addons-dist`). S-R06 is on the platform list with S-R07 (the build's speech folder and the fake engine).
- **Android's permission questions**: `pm clear` takes the microphone and the notifications away, and Android's question
  about them is an activity of the permission controller over the app's task: the speech cases ran on with it shown, and the
  check afterwards then did not start (`am start` brought the question to the front, not the app; "no start"). The script
  grants both after `pm clear`.
- **The upright window after the small interface** (S-S01): the panes' sizes were set as shares before the tablet's toolbar
  rows were fitted (a timer of `MobileBars`), which then took 45 px from the editor's row; the side row came back 17 px
  taller. `applyPaneSizes` gives the side row its own height back in a window of the size it was taken in.

## Android 0.100.0: Linux 0.100.1's functions on a tablet, the packs, FFmpeg 9.1, one system-test harness

- **The packs** (`packaging/android/android-deps-pack.sh`, one per recipe and ABI, pinned in `android.yml` and
  `android-system-test.yml`; the release builds them from source): Hunspell 1.7.6, OpenSSL 3.5.10, the crypto pack
  (`android-crypto.sh`: Linux's pins of Botan, RNP with sexpp, json-c, bzip2), the AI engine (`android-ai-engine.sh`:
  ggml, whisper.cpp, qwentts.cpp and Sonic at `tools/get-ai-engine.sh`'s pins, CPU only), **FFmpeg 9.1**
  (`android-ffmpeg.sh`). ONNX Runtime comes from its AAR (`android-onnxruntime.sh`), espeak-ng is built with the
  Windows CMake list (`android-espeak.sh`, Linux's data). A build step gets **no token**: packs are fetched from their
  public addresses and a new pack is published by the workflow's own step (`results/packs-to-publish.txt`).
- **FFmpeg 9.1 in place of Qt's 9.0.2**: Linux's version, archive pin, patches and Media Playback's decoders, with JNI
  and MediaCodec (the tablet's own codecs for H.264, H.265, AAC ...). `android-ci.sh` swaps the five libraries in the
  APK after Gradle (stored, aligned to 16 KB, a trial build signed again) and checks them; a release without them fails.
- **The parts** (`packaging/builtin-addons.txt`) are inside the APK (`assets/builtin-addons`), copied out and installed
  once **per APK** (version, version code and install time: `Addons.cpp`, `apkStamp`), as the AppImage carries Linux's;
  Speech Transcription's and Media Playback's libraries are checked before packing (`android-part-check.sh`). The
  three engine packages are release files (`<id>-android-arm64.qbpkg`); the x86_64 ones serve the emulator.
- **Android's own code**: the recording service (`RecordService.java`: the microphone's type for a recording, the data
  job's for a file, the stop through the service, the notification permission on Android 13+), the pen
  (`PenActivity.java`, `android/MobilePen.cpp`: samples to the window's thread), crash reports
  (`core/CrashGuardAndroid.cpp`), the microphone permission (Speech Transcription). **Android 9 and 10**: the program's
  data folder is the app's private folder (`core/Paths.h`; the shared one of 0.95 is copied once,
  `MobileFiles.cpp`). Speech Transcription's folder moves to `Documents/Quillbinder/Transcriptions` with the others.
- **Without ICU** (Qt for Android has none): saved web pages in windows-1252 or ISO 8859-15 go through the importer's
  own tables (`core/WebArchive.cpp`).
- **Transcription Model**: a model file of one's own is not offered on Android: its check runs the model in a second
  process of the program, which an app cannot start (the plug-in is in the APK and says so).
- **The release** (`release-android.yml`): the names follow `APP_VERSION_LABEL_ANDROID` (an empty label gives 1.0.0's
  names, which the verlines suite runs); it needs the published update file, refuses a second release of a version
  without "replace" and needs a passed run on `android-st` of the same source tree (`failed=0`; "untested" for an
  emergency).
- **The system test has one harness** (`tests/crashsafe`): Android's copy of 2026-11-16 is gone; its Android forms are
  inside `Q_OS_ANDROID` (sub-runs asked of the script, the in-process key sender, Qt PDF for PDF text, the program's ZIP
  reader, no drag) and in `crashsafe/cs_plat.cpp` (`notOnThisPlatform`: a second copy of the program, LD_PRELOAD,
  root, POSIX permissions, shell scripts, the X server). Android's own cases are `crashsafe/cs_android.cpp`. The app is
  built with the program's packs and gets Speech Transcription's part on the tablet.
- **The suites on the tablet** (`tests/android/suites`, `packaging/android/android-tests.sh`): every suite is a library
  of one test app (its `main` renamed), `qbui` and `qbcore` linked into one base library only (a PUBLIC link put both
  into every suite and filled the build machine's disk); each suite sets Qt's own dialogs and menu bar, as the program
  does (without them the first run hung at 26 questions). A hung suite leaves its threads' stacks (`debuggerd`).

### The full test on the tablets (runs 3 to 5 of android-st/0.100.0, 2026-12-05)

- **The tablet's size decides the interface**: below 1,920 x 1,080 physical pixels View > Small Interface > Automatic
  gives the small interface (inspector hidden, other toolbars). The Linux checks expect the full one, so the suites' and
  the system test's emulators have 1,920 x 1,200 pixels at 160 dpi; the small interface has suites of its own.
- **Fonts**: the suites name the fonts of Linux's test machines (DejaVu, Carlito, Caladea, FreeFont, Liberation).
  `android-tests.sh` installs Ubuntu's packages on the runner and pushes their `.ttf` files to `/sdcard/Download/qbsuites/fonts`;
  `suite_entry.cpp` adds them with `QFontDatabase::addApplicationFont` from a `Q_COREAPP_STARTUP_FUNCTION`, which Qt runs
  in the application's constructor, before the suite's first check (every suite library links Qt GUI for it).
- **Generic font names on Android**: Qt's Android font list has no "serif", "sans-serif" or "monospace", and a style hint
  can give any face (the third run got "AndroidClock" for serif). `fontfaces::mapGenericFamilies` maps them to the system's
  own fonts of `fonts.xml` (Noto Serif, Roboto, Droid Sans Mono or Cutive Mono) when they are there.
- **What is counted**: the writer's rule for Windows 0.90.4; the 50 suites that pass (3,171 checks) are SUITES, the others
  are listed in the script's header with the reason seen (Python tools, Linux packaging, the fault library, child runs,
  Linux add-on packages and fake engines, poppler) or as "not examined yet" (to-do item 157). Hangs at native dialogs
  were the first run's problem: `AA_DontUseNativeDialogs` and `AA_DontUseNativeMenuBar` in every suite, as the program has.
- **Pitfalls seen**: a window that closes itself with `WA_DeleteOnClose` must be held with `QPointer` in a test (ls7
  crashed once on Android, by chance never on Linux); `Q_OS_LINUX` is defined on Android too (a Linux-only check needs
  `!defined(Q_OS_ANDROID)`); a suite whose main window part is missing on the tablet can end with SIGSEGV in its own code
  (the stack's top frames are in `libqb_<suite>_tests.so`).

### The system test on the tablets (runs of android-st/0.100.0, 2026-12-05)

- **The harness makes the tablet's own start** (`tests/crashsafe/cs_common.cpp`): `setUpProgram()` calls
  `qb::mobile::installCare()`, `installTouch()` and `tabletBeforeWindow()` once, `openWindow()` calls `installTouch()`,
  `fitToolbars()` and `startTablet()` for each window, as `src/main.cpp` does (without it A-F01 found no shared folders
  and no File > Files on This Tablet). `android/Mobile.h` comes after a Qt header: `Q_OS_ANDROID` is Qt's.
- **A fresh home per case**: `fresh()` clears the app (`pm clear`) and its folder on the shared storage (both paths,
  `/storage/emulated/0/Android/data/<pkg>` and `/data/media/0/Android/data/<pkg>`; `pm clear` leaves it). Each case's crash
  and freeze reports are pulled into its logs (`reports/`).
- **Android's record of an app's ends** (`ApplicationExitInfo`): with the app's data cleared, the program takes the
  records of earlier cases' ends for new and writes them as reports ("this is the version of the next start"). The check
  afterwards counts only those since the case's start (`QB_CS_CASE_START` from the runner).
- **A case's results on the tablet** stay until its sub-runs ended (S-Z02@second opens S-Z02's project and key file).
- **Platform list** (`cs_plat.cpp`): the fake AI engine's cases (S-J01, S-J03 to S-J05, S-J07 to S-J09, S-G05), Python
  (S-A10), GnuPG (S-Z05), the Transcription Model (S-R07), the encrypted forms of the LD_PRELOAD cases; S-S01, S-K04 and
  S-W16 have Android forms.
- **Found and fixed**: `AiModelWindow::open` from a dialog (Play in the pronunciation window without the engine): the
  model window, a child of the dialog, was hidden in the dialog's destruction, and Android delivered the focus to the
  half-gone dialog at once (`QPlatformWindow::setVisible` flushes the window system's events there): SIGSEGV in
  `QDialogPrivate::setDefault`. It now closes on the dialog's `finished`.
- **The emulator's EGL library** (`libEGL_emulation.so`) can abort in its destructor at the end of a process that drew with
  OpenGL (S-H02's handwriting pad): a crash report of the emulator, not of the program.
- **Still to examine** (to-do 160): the speech tool does not load in the system test's app (S-R01, S-R05, S-R06, U-23;
  its part installs: "is there already"), A-A01@loaded, C-31 (a lock of a running program here), S-A02, S-S03 and S-S01's
  upright window, S-T03, S-D05 and S-D05e (the emulator's typing speed).

## Android 0.95.0 (2026-11-26): the tablet's texts translated, the dictionaries as add-ons, rows chosen by name

- **The tablet's own texts** (`android/MobileOpen.cpp`, `android/MobileFiles.cpp`, the Android About text in
  `ui/MainWindow.cpp`) were English or German chosen in the code; they are `QCoreApplication::translate("Mobile", ...)`
  and `tr()` texts now, in all ten translation files (17 in context `Mobile`, one About text). The Linux program never
  asks for them; its compiled files differ from before only by these 18 entries.
- **The spelling dictionaries of the nine new languages** are the add-ons of Linux and Windows (no platform, no
  libraries): `android-ci.sh` stages and packs them as `dictionary-<code>-android.qbpkg` (and checks them: nine, no
  platform, no runtime, a `.dic` and an `.aff` each, a `minApp` this APK has); `release-android.yml` signs and publishes
  them, and its update-file check wants the nine in Android's block with files of this release. English and German stay
  assets of the APK. `addons::fitsRuntime` lets a package without libraries in on Android, so the Linux packages would
  install too.
- **The start check's File menu rows** (to-do item 107): with the menu open (the program's line "tablet: menu open:"),
  the Android 9 tablet still lost the first key in two of four steps (run 45866598342: Open Project gave New
  Project's window, Save As gave Save). `android/MobileCare.cpp` logs each row the keys reach ("tablet: menu row:",
  `QMenu::hovered`, menus of the menu bar only), and `android-emulator.sh`'s `choose_row` presses until that row is
  named (its "&" and "..." left out). Run 45871565839: the four windows right on both tablets, and step O reached the
  Files app on Android 9 as well.
- **A virtual mouse and keyboard** (to-do item 34, a first part): Android 14's `uinput` command (frameworks/base/cmds/uinput,
  pseudo-JSON from a file; the device goes away when the file ends) registers one device with `EV_KEY` (Esc, the left
  Ctrl, Shift, Alt, F, the three mouse buttons) and `EV_REL` (X, Y, wheel). Its pointer starts in the middle of the
  screen, over the text. Ctrl held + three wheel steps zoomed the editor three times (`ui/Zoom.cpp` logs "zoom: Ctrl +
  wheel" on Android only); Alt + F opened the File menu. The Files app of step O can still be in front: the step starts
  the app first. Android 9 has no `uinput`. Left: Ctrl / Shift + click, the menu bar under the mouse, a pane's line
  dragged, the German layout (the pointer's place after relative moves depends on Android's acceleration: not tried).
- **Ctrl + letter on a Cyrillic layout** (item 111): Qt 6.12.1 for Android takes the key from Android's key code
  (`androidjniinput.cpp` `mapAndroidKey`: `KEYCODE_A` to `KEYCODE_Z` become `Qt::Key_A` to `Qt::Key_Z`); the layout
  changes only the character, so the shortcuts' letters do not move. From the source; not tried with real key presses.
- **Tests**: `qb_mobile_tests` 131 checks (10 new: the Profiles and Labels toolbars at 1472, 1280, 960 and 800 px, the
  built-in profile's columns on a 1280 px tablet and its way back, a dictionary add-on installed and checking words;
  a question during a profile switch is answered by a timer, since it runs its own event loop);
  `qb_mobile_fit_tests` 32 checks at each of the nine sizes (66 windows, Manage Profiles among them). The system test,
  quick profile (run 45867380904): 186 cases, 185 clean, 9 skipped; S-D01 passed on both fixtures (to-do item 108:
  the fast writer's p99 85 ms); S-D05 (b) at 200 WPM while autosaves run: a backlog of 4 keys (the limits are 2 and 3), every
  key there and every delay within its limits.

## Android 0.93.2 (2026-11-25): NDK r30, the on-screen keyboard with a keyboard attached, the system test's harness

- **NDK r30** (30.0.16248370, Clang 21): Qt 6.12's documentation (read 2026-11-25) names it as the NDK Qt 6.12 is
  built with and asks apps to use the same; Android 9 to 17 (API 28 to 37) are supported. With r27c the system test
  app ended at once: Qt Test's library needed `std::__ndk1::__hash_memory`, a function of r30's libc++ (the released
  APK carried every function it needed). `QB_NDK` in `android.yml`, `release-android.yml`, `android-system-test.yml`
  and `addon-release-android.yml`; the packs of Hunspell and OpenSSL have new recipes (the NDK's version is part of
  them) and the translator's engine libraries new cache keys, so their first runs build them. No NDK since r26 raised
  the lowest API (21); the app's lowest stays 28, and the start check proves it on Android 9.
- **The on-screen keyboard** (to-do item 34): Qt 6.12.1's `QTextEdit::keyReleaseEvent` and
  `QPlainTextEdit::keyReleaseEvent` call `QWidgetPrivate::handleSoftwareInputPanel()`, which calls
  `QInputMethod::show()` while `QApplication::autoSipEnabled()` is on: every key let go asked Android for the
  on-screen keyboard explicitly, and a click did the same. The filter of `installCare()` (MobileCare.cpp) reads
  Android's `Configuration.keyboard` and `hardKeyboardHidden` before each key release and mouse release and switches
  `autoSipEnabled` off while a physical keyboard is in use (Android's own rule of `InputMethodService`: keys, not
  hidden), on again without one. Android's setting `show_ime_with_hard_keyboard` is read only for System Information
  (a hidden setting; it may be refused to an app: then "not known"). The preview test checks the switch with a
  stand-in for Android's answer (`mobile::setKeyboardStateSource`, fit test part "keyboard", 4 checks a size).
- **The start check**: Android 14's tablet has a keyboard attached (`hw.keyboard=yes`; S2 says whether the on-screen
  keyboard came up), and with `[emu-api28]` in the commit message a second tablet with Android 9 and none (the
  on-screen keyboard in play; Android's storage question answered by its Allow button, found with `uiautomator dump`;
  files `emu28-*`). The File menu scrolls on the 1472 x 920 screen: its last command (Show Project in File Manager)
  is reached with Up and Enter; the text's popup is closed before the File menu steps.
- **The system test's harness**: lines of the program's output that are no case (the emulated graphics driver's) are
  counted out of the list; no list is a failure (exit 3, the job fails, its files are still uploaded); S-K01 accepts
  any family of the Word file the tablet calls fixed-pitch; S-T04 reads the Word file and the e-book with `ZipReader`
  (the other cases' desktop programs: `touch` and `chmod` are in Android's toybox, `mount` is refused and the case
  says so, `java` and `soffice` are asked for only where they exist). S-T03: a paste logs what Android's clipboard gave
  and whether the program's own copy was taken (`clipboard: paste; ...` in logcat).
- **The quick system test on NDK r30** (run 45557268944, 8 tablets): 184 cases, 178 clean. Harness faults fixed: Save
  As's format question (S-P03, S-T04: `formatQuestionLater`), the translator's direction (A-A01: two "Translate"
  entries since 1.3), Help > Report a Problem (U-05: the browser puts the app away and Qt stops its event loop, the
  case hung). The start check's step K left the "Backup saved" window open (at the top left with no on-screen
  keyboard), which took P's typing and the File menu steps; K closes it by its OK.
- **S-T03, a figure cut and pasted** (the paste's new log line): the own copy at the paste had "text 0 characters";
  `createMimeDataFromSelection()` was asked again with no selection after the cut and replaced it with a copy of
  nothing. Only a copy with a selection is kept now. S-T03's right click went to a picture 2000 px below the
  screen (the editor stood in a scroll area of its own); the harness brings the place into sight there first.
- **Show Project in File Manager on Android 9**: DocumentsUI of API 28 ends itself on a `document/` address
  (`DocumentsContract.getRootId`: "Invalid URI"); below API 29 `MobileOpen.cpp` sends the storage root
  (`root/primary`, `vnd.android.document/root`).
- **Licenses**: `collect-licenses-android.py` takes Qt PDF 6.140.0 from the Windows list as a part of its own (its
  parts with Qt WebEngine's source), libc++'s text from LLVM 21.1.0 (the same text as 18.1.8's); `release-android.yml`
  fetches Qt PDF's archive when `third-party-sources` lacks it (MD5 as the Qt Project publishes) and names it in
  `THIRD-PARTY-SOURCES-android.txt`.

## Android 0.93.0 (2026-11-24): Qt 6.12.1, the workarounds gone, the shared 0.93.0 items checked on a tablet

- **Qt 6.12.1 for Android** (`packaging/android/android-qt.sh`): Qt PDF is a "Qt Extensions" module since Qt 6.12 and is
  listed only under Qt 6.12.0; the script installs Qt 6.12.1 with Qt Image Formats and, when Qt PDF is missing, takes
  Qt PDF's files from the newest earlier patch release (`--noarchives`), as `tools/get-qt.sh` and
  `packaging/windows/win-qt.sh` do. Run 45415663597: "Qt PDF taken from Qt 6.12.0's repository folder" for both ABIs.
  Runtime id `android-qt6.12-r2`. The license list (`resources/licenses-android`) was made anew with
  `collect-licenses-android.py` (Qt 6.12.1; forkfd and libtiff from the v6.12.1 tags). Qt's Android manifest template
  is the same in v6.12.0 and v6.12.1.
- **Both workarounds of 0.92.0 are gone**, read in qtbase v6.12.1 before: `qandroidplatformopenglwindow.cpp` makes the
  surface without the "deadlock protector" (so `src/android/MobileWindows.cpp` and the program's use of Qt's private
  headers are gone), and `androidjniinput.cpp` hands `metaState` to mouse and wheel events (so `MobileCare.cpp` no
  longer keeps Ctrl, Shift, Alt and Meta; the fit test sends them with the mouse, as Qt 6.12.1 does). Qt's other uses
  of that lock only warn and go on: the start check found one warning from `QAndroidEventDispatcher::processEvents()`
  while the keyboard program called; it now counts the fatal kind (`eglSurface`) apart. The program ended 0 times.
- **The mind map's overview by finger** (item 42): the overview lies on the board view's viewport, so `waits()` in
  `MobileTouch.cpp` took a finger on it for a swipe of the board (it scrolled the other way). A finger on a
  `MindMapOverview` is now a mouse (tap, drag of the rectangle, the grip). In a narrow view the overview can be
  80 x 30 px, and its grip (made large enough for a finger) takes much of its right part.
- **Unloading on a tablet** (item 39): checked in the preview on a project of 300 documents. Qt for Android commits the
  word the keyboard is composing when the text is reset, committed or touched elsewhere
  (`QAndroidInputContext::reset`, `commit`, `touchDown` call `focusObjectStopComposing`); a shown document is never
  unloaded, and a committed word makes it unsaved, so it is kept.
- **File > Save As** (item 25): the format is asked first under `Q_OS_ANDROID` (`MainWindowFormat.cpp`); compiled in
  run 45415663597, and the start check opens it with the keyboard up (place 175 in the File menu at 1472 x 920).
- **The update file** (item 36): `tools/update-feed.py` gives Android's block the add-ons without a runtime from Linux's
  block of the published file (their files stay in the Linux release).
- **Version line** (item 31): the first Android configure took `APP_VERSION_ANDROID` (summary: "version: 0.93.0").
- **Tests**: `qb_mobile_tests` 120 checks (16 new: the overview at 800 x 1200 and 412 x 860, unloading, the update
  file), `qb_mobile_fit_tests` 28 checks at each of the nine sizes.

## Android 0.92.0 (2026-11-20): pulled to Linux 0.92.0 in the one repository, a tablet with keyboard and mouse

What 0.91.3 showed on a tablet with an external keyboard and mouse (the findings of 2026-11-16): About could not be closed, some windows had no button that closes them, menus hid and
jittered and did not fit at small sizes, Ctrl + wheel did not zoom, and the binder's width could not be changed
upright. The decisions: Android 0.92.0 at the function level of Linux 0.92.0, on Qt 6.12.0 with a workaround for Qt's
fault (Qt 6.12.1 later as Android 0.92.1), all the program's own points of the report, the pin and the padlock by
touch, the check for updates that only tells and opens the APK in the browser, released without a trial build.

- **`src/android/MobileCare.cpp`, `mobile::installCare()`** (main.cpp right after the style; the system test app's
  `cs_common.cpp` too): switches `windowcare::tabletMode()` on, wraps the style (`TabletStyle`: `SH_Menu_Scrollable`,
  `PM_SplitterWidth` 7 with three dots), and one application filter:
  - **Keys with the mouse**: Qt 6.12.0 for Android (`androidjniinput.cpp`, `mouseDown/Up/Move/Wheel`) sends mouse and
    wheel events with `Qt::NoModifier`, and each clears `QGuiApplicationPrivate::modifier_buttons`. The filter keeps
    Ctrl, Shift, Alt, Meta from the key events (a modifier key's press and release; the other keys carry the state)
    and adds them with `QInputEvent::setModifiers` to mouse and wheel events. It acts on the window's event too, so
    that `QApplication::notify` captures the corrected modifiers again for the widget's event: Qt's item views read
    the global state in `currentChanged` (`selectionCommand(index, nullptr)`), and Shift + click failed in the
    preview until the clicks went through the window as on Android (`QTest::mouseClick(QWindow *, ...)`).
  - **Back** (`Qt::Key_Back`; Qt puts the app away when the press was not accepted, `keyUp` in the same file): a
    popup, a tip, the modal window, the active window or the window shown last (non-modal windows such as Targets
    do not get the keyboard) is closed; with the main window alone the filter does nothing.
  - **Windows** (on `Show`): one of the program's own dialogs (`QDialog` or `qb::...`, not Qt's message boxes and
    file dialogs) or a `QMainWindow` with no button at all gets a Close row (`windowcare::addCloseButton`, a bottom
    toolbar for `QMainWindow`); a dialog that cannot be as small as the usable area gets its layout moved into a
    `QScrollArea` (`setLayout` takes a layout from another widget), its `QDialogButtonBox` rows below it, and its
    least size reset (the old layout had set it); then `windowcare::fitInto`. Again on `availableGeometryChanged`.
  - **Menus of the menu bar**: when `QMenuBar` put one over the bar (it does when the menu fits neither below nor
    above), it is moved below its title and made as high as the room; it scrolls (`SH_Menu_Scrollable`).
  - **Panes**: a `QStackedWidget` of the main window counts only its shown page for its least width (the other pages'
    horizontal policy `Ignored`, restored when shown): text 402 -> 275, inspector 317 -> 253 px, so at 800 and 736 px
    upright the binder, the text and the inspector fit and the line moves.
  - **The line between panes by mouse**: a real mouse (`MouseEventNotSynthesized`, device type `Mouse`) pressed up to
    9 px beside a `QSplitterHandle` drives the handle, as `MobileTouch.cpp` does for fingers.
- **Shared code behind `windowcare::tabletMode()`** (compiled on Linux, never on there): `BinderTree::pinShownOn`
  (the row under the mouse, on a tablet also the one selected row; a click on a pin that is not shown does nothing
  there), a tap on the padlock shows `lockTip` with `QToolTip` after the release, `showItemContextMenu` adds
  `fixMindMap` and `releaseMindMap` for the binder, `showAbout` is a `QDialog` with a `QTextBrowser`.
- **The check for updates**: `Offer::Kind::NewApk` for a system `android-...`: always the block's `"apk"`, never a
  program update; `UpdateChecker::installNext` opens its address with `QDesktopServices::openUrl` (the browser
  downloads, Android installs; no `REQUEST_INSTALL_PACKAGES`). Four texts only Android shows, in the translation
  file. `tools/update-feed.py --system android-arm64`: `"apk"`, the add-ons with `platform: android-arm64`, the
  headlines of `## Android <version>` first. `release-android.yml` writes and signs Android's block, checks that the
  others are unchanged, and publishes it with the page.
- **Translation and Proofreading 1.2**: `packaging/android/android-translator.sh <abi> <out>` (the add-on's own
  `build-deps-android.sh`, cached by the workflows under its hash and the NDK; its CMake project with Qt's Android
  toolchain; `check-exports.sh`; `make-addon-android.sh`; then the libraries' machine, 16 KB segments and needs) ->
  `translation-proofreading-android-<arm64|x86_64>.qbpkg`. `android-ci.sh` puts it into `assets/full-addons`
  (`QB_ANDROID_FULL_ADDONS`: the release's signed one). `mobile::installFullAddons("assets:/full-addons")` (main.cpp,
  before the plug-ins load) copies the packages out of the APK and calls `addons::installBundled` (once per version).
  The release: `build` -> `sign-packages` (add-on key, certificate of the release key) -> `sign-apk` (the signed
  package replaces the unsigned one in the APK with `zip -0`, checked by SHA-256, then zipalign and apksigner with
  `--v4-signing-enabled false`). The system test's build job makes the x86_64 package (`QB_ST_ADDON_FILE`); the
  model comes from this repository's `models-1`.
- **Packs**: their pre-releases name content, license and source (`about` in `android-deps-pack.sh`); made anew in this
  repository by the first run, pins in `android.yml` and `android-system-test.yml`.
- **Tests**: `tests/mobile_fit_tests.cpp` (`qb_mobile_fit_tests`, preview only), run by
  `packaging/android/run-tablet-fit.sh <build>` at nine sizes (1472x920, 1472x836, 1920x1080, 1280x720, 1178x660,
  960x540, 800x1200, 736x1100, 1472x420): 24 checks each, 62 windows opened by 73 commands (every command with "..."
  and the Help menu), each inside the screen, its buttons in view, a button that closes it, Back closes it; every menu
  below the bar, one column, its last entry in reach; About; Back; Ctrl/Shift + click and Ctrl + wheel through the
  window; the line by mouse; pin and padlock; `offersFor` on Android; the APK's add-ons. `QB_FIT_ONLY` runs parts,
  `QB_FIT_WIDTHS=1` prints which widgets decide the panes' least widths. `qb_mobile_tests`' check that the install
  command is hidden on a tablet was stale since 0.91.3 and now expects it shown.
- **Not here**: the Android trial key stays per run; `official-addons/translation-proofreading.json` keeps its Android
  block (a Linux suite, v0913, reads the file); the menus' jitter on the writer's tablets is not explained (each menu
  is a new Android surface under `WindowGuard`, and Qt asks for the on-screen keyboard when a menu closes).

## The translation add-on as an official add-on for Android (2026-11-16)

The second step after the public APK (the APK first, the add-on next): Translation and Proofreading 1.1 for Quillbinder for
Android, built, signed and published by the project like the Linux and Windows add-ons (`docs/official-addons.md`).

- **The entry's `android` block** (`official-addons/translation-proofreading.json`): the add-on's commit
  `d0316b5ae568` (main after its Android work), its own commands (the add-on's `packaging/build-deps-android.sh` for
  arm64, cmake with Qt's Android toolchain, `tests/check-exports.sh` with the NDK's `llvm-nm`,
  `packaging/make-addon-android.sh`), and `toolchainLibraries`: LLVM's OpenMP runtime of the NDK, linked into the
  engine (no source folder of its own; the release's SOURCES.txt names where it comes from).
- **`tools/addon-entry.py --android`**: the block checked like Windows' (`check_system_block`), the tag
  `addon-<id>-<version>-android`, the cache key `...-ubuntu-24.04-android`; `check-package` wants platform
  `android-arm64`, the Android runtime of `CMakeLists.txt` (its second `APP_RUNTIME`, inside `if(ANDROID)`), minApp
  0.91.3 or later, no Windows files, and with `READELF` (the NDK's `llvm-readelf`; without it the check fails) every
  library for AArch64, needing only Android's own libraries, `libc++_shared.so` and Qt's `_arm64-v8a` libraries, and
  LOAD segments aligned to 16 KB. Sources: `<id>-<version>-android-source.tar.gz`; the release text tells how to install
  on the tablet.
- **`.github/workflows/addon-release-android.yml`** (public only, started by hand, input `publish`): prepare (the entry,
  "published already?", the newest `v*-android-*` release at 0.91.3 or later) -> build (Ubuntu 24.04, NDK
  27.2.12479018 by sdkmanager without pipefail, Qt 6.12.0 for Android arm64 and for the build machine by aqtinstall
  3.3.0, kept in a cache; the add-on's setup and steps; the package check; sources; release text) -> sign (the add-on
  key, vouched for by the release key) -> publish (`... for Android (official add-on)`, never "Latest"). No install
  check: Quillbinder for Android runs only on a tablet; the same source's x86_64 build ran in the Android system
  test (trial builds 25 and 26).

## The first public Android release (0.91.3 experimental, 2026-11-16)

Decided on 2026-11-16: merge and release; the APK now, the translation add-on for Android
as an official add-on in a second step; app id **`io.github.shelin_boop.quillbinder.app`**; the key made by Claude and
kept by the writer; the name carries "experimental", like Windows.

- **The key**: PKCS #12, RSA 4096, alias `quillbinder`, certificate "CN=Quillbinder, O=The Quillbinder project", valid
  until 2126; made with keytool in the session, handed to the writer with its password, then deleted there. Secrets of
  this repository: `QB_ANDROID_KEYSTORE` (base64 of the file), `QB_ANDROID_KEYSTORE_PASS`. Its certificate's
  SHA-256 is in `packaging/android/release-key.txt`; the workflow refuses another key. **Every later public APK must be
  signed with it** (Android installs an update only from the same signer).
- **`.github/workflows/release-android.yml`** (started by hand): version (tag
  `v<version>-android-experimental`; a Linux release of the same functional level must exist) -> build
  (`android-ci.sh` with `QB_ANDROID_RELEASE=1`: the permanent id, `QB_ANDROID_VERSION_NAME`, the file name
  `Quillbinder-<version>-experimental-android-arm64.apk`, unsigned, the packs not published) -> sign-apk (zipalign
  `-P 16`, apksigner with the key, then apksigner's signer and v2 scheme, the 16 KB borders, aapt2's id and version
  name checked) -> sources (what `resources/licenses-android/index.json` names and `third-party-sources` lacks: OpenSSL,
  checked against the SHA-256 pinned in `android-openssl.sh`) -> sign-checksums (`SHA256SUMS-android.txt`, the release
  key) -> publish (never "Latest") -> download-page. No test suite runs there: the work branches' Android build and
  system test checked the same source. Started with
  `gh api -X POST repos/Shelin-boop/Quillbinder_Collection/actions/workflows/release-android.yml/dispatches -f ref=main`
  (`-F 'inputs[publish]=false'` builds, signs and checks only; `-F 'inputs[page_only]=true'` only the page).
- **Trial and public side by side**: trial builds keep `...quillbinder.trial` and the trial key; the public app is
  another app on the tablet (its own data). `CMakeLists.txt`: `QB_ANDROID_PACKAGE`, `QB_ANDROID_VERSION_NAME`.
- **The page and the other workflows**: `tools/download-page.py`'s Android card got its first steps (install from the
  browser or Files, "All files access"); release-windows.yml and release-android.yml take the newest Linux release
  without `-windows-` and `-android-` tags. The README's Android part and the manual's "On Android tablets" (section
  1) name the release. `docs/CHANGES.md` gets no entry of its own (as for Windows 0.91.3: its first section is Linux's
  and feeds the program update's news).

## Android 0.91.3: add-ons, the translation add-on, Android's own system test (2026-11-16, trial builds 25 and 26)

Job 4 continued after the writer's pause for the new working rules (sections 8, 10, 11). The writer's answers of
2026-11-16: Android takes the number 0.91.3, like Windows; **signed add-ons are allowed on Android** (before: one full
APK, no add-ons); the translation add-on is built for Android in its own public repository; everything, including the
system test's run. `main` 6c23dfd (Linux 0.91.3) was merged into `android/full`. Everything is Android's own switch:
`src/android`, `packaging/android`, `tests/android`, `if(ANDROID)`, and blocks inside `Q_OS_ANDROID` in shared files
(`core/Addons.cpp`, `core/Platform.cpp`, `compile/PluginManager.*`, `ui/ToolHost.cpp`, `ui/AddonDialogs.cpp`,
`ui/TextEditor.cpp`, `ui/LinkOpen.cpp`). Linux proof each time: the standard build, `qb_tests`, `v060`, `fixes`,
`v0611` and a 10 % sample, 0 failures.

- **Add-ons on Android**: `addons::addonsRoot()` is `AppLocalDataLocation/addons` (the app's private folder: Android
  runs no library from the shared storage, where `dataDir()` is); an add-on's data (models, settings) stays in
  `dataDir()`. The package system is `android-arm64` or `android-x86_64` (the emulated tablets; `Platform.cpp`). A
  package with libraries for another system or processor is refused with its reason, a program update (kind `core`)
  too: a new Quillbinder for Android comes as a new APK. A package without libraries names no system and fits every
  one (trial 26; trial 25 refused themes and templates: S-A07). The texts that only Android shows are English and
  German side by side (`androidSay`: German when the program's German translation answers for one of the
  installer's own texts), never through the shared translation file. After an install the program starts again
  through Android's launch intent (`NEW_TASK | CLEAR_TASK`, then `System.exit(0)` after 400 ms;
  `relaunchApplication`). The Add-on Manager hides the program-version part and the folder button; File > Install
  Update or Add-on is shown again (`MobileStart.cpp` hides only `integrate`), its file window opens in Download.
- **Type information across libraries** (trial 26): `Host::extension()` reached a tool's interface 1.1 by a
  `dynamic_cast<QObject *>` from `tools::ToolInterface *`. On Android that finds nothing: the interface has no key
  function, so the program and each plug-in keep their own copy of its type information (libraries loaded side by
  side, not merged), and Android's C++ library compares type information by address. The tools' sections in
  File > Options, their inspector tabs and toolbar buttons were missing (A-A01 on the tablet). Now
  `PluginManager::toolObject()` keeps the loader's object of each tool, and `Host::extension()` uses it on Android.
  Any other `dynamic_cast` across a plug-in's border would fail the same way (`qobject_cast` works: it compares the
  interface's name).
- **Clipboard** (`TextEditor.cpp`): Android's clipboard carries plain text and HTML only (through Qt). The program
  keeps its own last copy (`createMimeDataFromSelection`) and pastes it while the clipboard's text equals the copy's
  (object characters U+FFFC taken out, white space simplified: a figure alone, S-T03).
- **Links** (`LinkOpen.cpp`): app packages (`apk`, `apks`, `apkm`, `xapk`, `aab`) are refused as programs. Files on
  the shared storage never carry the right to run (chmod is refused there), so a file without an ending is asked
  about, not refused.
- **Packs (D1)**: `packaging/android/android-deps-pack.sh` (see `packaging/android/README.md`). Pinned on 2026-11-16
  from run 43851207847: `hunspell-arm64-v8a`, `hunspell-x86_64`, `openssl-arm64-v8a`, `openssl-x86_64`. A new NDK or
  a changed build script makes a new recipe: the next run builds it, publishes it and prints the `pin:` line.
  `android.yml` also runs on `main` when the merge message names `/android/` (build only; `android-ci` untouched).
- **The translation add-on for Android** (1.1 was built in the add-on's former repository, branch `addon/android`;
  since 0.92.0 its source is `addons/translation-proofreading` here): CTranslate2 4.9.0 with Ruy (oneDNN is for x86 only), SentencePiece 0.2.1, LLVM's OpenMP linked in
  (`-static-openmp`), 16 KB pages, plain `.so` names (`SUFFIX ".so"`), `CMAKE_FIND_ROOT_PATH_MODE_* BOTH` for the
  engine's own libraries. Its workflow builds both ABIs on the public repository's free runners, checks exports, the
  libraries each needs and the 16 KB pages, and puts `translation-proofreading-1.1-android-<abi>.qbpkg` and
  `SHA256SUMS-android.txt` on its pre-release `test-android` (nothing on its `main` yet). Models come from its release
  `models-1` (Models... in the add-on) or from a folder.
- **Android's own system test** (until Android 0.100.0; since then one harness, see above): a copy of Linux's system test (6c23dfd),
  changed only there; Linux's cases are untouched. 189 cases: 21 taken out (fault library, a second real program,
  Linux's key sender), 4 new (A-F01 folders, A-A01 the translation add-on, A-K01 killed while typing, A-H01 Home
  then killed). The script (`packaging/android/android-system-test.sh`): sub-runs `<case>@<variant>`
  (`subcases.txt`, `QB_ST_KEEP_DATA=1` keeps the app's data), needs K and H (the script kills the app after
  `kill-now` / Home and 6 s after `home-now`, then `--verify`), T (the add-on's Android package, checked against its
  SHA256SUMS, and the model opus-mt-de-en fetched and put under `QB_CS_SOURCE`), named cases shared among the tablets.
  Waiters of one kind of window answer in the order they were armed; a waiter that already looked in vain ends at
  the next step or at the next waiter of its kind (U-04, U-05, S-C04, S-T01). On the desktop:
  `-DQB_MOBILE_PREVIEW=ON`, target `qb_android_st_preview`.
- **First full run** (run 43856407155, quick profile, 8 tablets, Android 14, 18 to 41 min each): 180 cases and 6
  sub-runs; 172 clean, 12 with failed checks, 1 stopped at its time limit (S-E04: the tablet is about 3.5 times slower
  than the Linux machine, now factor 3), 1 ended early (U-04, a crash in the old waiters), 9 skipped (Speech
  Transcription is not built for Android). Program findings fixed in trial 26: add-ons without libraries, the type
  information, a figure through the clipboard, `.apk` links. Harness findings fixed: the waiters (U-04, U-05, S-C04,
  S-T01), A-A01's packages, S-I12's expectation. **Lost**: the logs of the fifth tablet (S-K01, S-T04, S-D01 with a
  failed check each): the next run deleted them before they were read (read each tablet's files as soon as it ends;
  its summary lines are also in the job's log).
- **Check runs**: run 43870845331 (15 cases on 2 tablets, trial 26's code): A-A01 and A-A01@loaded clean (the
  translation "The house is old and the weather is nice." in 41 s, the model's first load included; the tool's
  Options section there), S-A07, S-I12, S-C04, S-T01, S-A02, S-A03, C-12, S-W16, U-05 and its two sub-runs clean;
  S-T03, S-I01, S-D05 failed checks; S-E04 stopped at its time; U-04 crashed again. Run 43879216552 (6 cases):
  S-T03, S-D01, S-K01, S-T04 failed checks, S-E04 stopped at its time after its last step (436 menu entries chosen,
  2.5 s a step: its estimate is now 500 s), U-04 crashed again (SIGSEGV inside a `withModalTry<QDialog>` answer, 23 s
  after the start; now guarded with `QPointer` and its window named in the log: not yet run on a tablet).
- **Open after the check runs** (each needs a look on the tablet or in the next run): S-T03, a figure cut and pasted
  does not come back (the clipboard's text equals the cut text; the program's own copy works in S-W16 and, with a
  clipboard reduced to text and HTML, on the desktop; cause not known); S-K01, the Word file loses the monospace font
  of a text message (probably the font name Android gives, not known); S-T04, the e-book's tables, figures with
  captions and alt text (no detail logged); S-D01, a typing gate with a p99 of 183 ms and a backlog of 3 keys on the
  emulator.
- **Found for a Linux job** (Linux code, not changed): the main window's undo watcher (`MainWindowUndo.cpp`) is
  reached during `~MainWindow`. U-05 (2026-11-14) crashed in it; on 2026-11-16 valgrind showed the second form: when
  the keyboard was last in an add-on's panel (a child of the main window made after `m_undoNamesTimer`),
  `~QWidget` deletes the timer first and then the panel, whose `destroyed` starts the freed timer (writes of 4 and
  8 bytes, "corrupted double-linked list" at the end). Likely when a writer quits with the keyboard in the
  translation add-on's panel (`main.cpp` keeps the window on the stack); not tried with the real program. Fix:
  disconnect `m_undoWatch` and the `focusChanged` connection in `~MainWindow`, or make the timer a `QPointer`.
- **Open**: S-I01 types into the inspector's notes with 120,000 characters: a median of 154 ms per key on the
  emulated tablet (the desktop preview: 1 ms; the main editor on the tablet with a 60,000-word text: 9 ms); the cause
  is not known. S-D05: a backlog of 3 keys at 200 WPM on the emulator (the limit is 2), every delay within its
  limits; whether a real tablet passes is not known. Speech Transcription for Android, audio and video, recording,
  crash reports: not done. Neither trial build nor the add-on has run on a real tablet yet (the writer's test).

## Android: the full version (2026-11-14, trial builds 19 and later; branch `android/full`)

Decided after build 18: close the gap to the Linux version, merge, make it a full version with the missing functions,
keep projects and backups in Downloads or Documents, then adapt the system test and make a full run, and after that
try the first release. #69 is merged (main b7a46e8). All of this is Android's own switch: `src/android`,
`packaging/android`, `tests/android`, CMake inside `if(ANDROID)`, and blocks inside `Q_OS_ANDROID` in
`main.cpp`, `compile/PluginManager.cpp`, `ui/MainWindow.cpp` (the About text), `tests/crashsafe_tests.cpp`,
`tests/crashsafe/cs_common.cpp`.

- **Shared folders** (`src/android/MobileFiles.cpp`): Qt's "Documents" on Android 11+ is the app's own folder
  (`/storage/emulated/0/Android/data/<id>/files/Documents`: no other app shows it, deleted with the app). Projects go
  to the tablet's `Documents/Quillbinder`, backups to `Documents/Quillbinder/Backups`, exports to `.../Exports`,
  Scratch Pad notes to `.../Scratch Pad`. That needs Android's "All files access" (`MANAGE_EXTERNAL_STORAGE`; the
  writer switches it on on a page of Android's settings, opened with the intent
  `android.settings.MANAGE_APP_ALL_FILES_ACCESS_PERMISSION` and `package:<id>`; Android 9 and 10: the storage
  permission through `Activity.requestPermissions`, with `requestLegacyExternalStorage`; that path was never run).
  `settleFolders(folders, own, access)` moves only settings that are empty or name one of the app's own folders
  (`AppSettings::lastProjectDir`, `welcomeFolder`, `backupDir`, QSettings `export/location`,
  `tools/scratch-pad/folder`); without access it takes settings inside the shared folder back. `tabletBeforeWindow()`
  (main.cpp, after the settings are read) settles when the access is there; `startTablet(&w)` (after `w.show()`,
  before the first start's window and the welcome project) shows the question `filesOnTablet` once
  (`android/filesKeptInApp` when declined) and adds File > Files on This Tablet. File windows (Qt's own): the shared
  folders at the side, and a window that would open in one of the app's own standard folders opens in the projects
  folder (`watchFileWindows`). Texts of Android-only windows are English and German side by side (`say()`), never
  through the shared translation file. **Seen on the emulated tablet (run 19): the question, shown right after the
  main window, did not get a keyboard's Enter, and Android's Back key then put the whole app away; a finger's tap
  works (run 20).** The window closes by itself when the access appears.
- **One full APK**: the dictionaries (the Windows program's: `packaging/windows/win-dictionaries.sh` run by
  `android-ci.sh` into `.apk-assets`, `-DQB_ANDROID_ASSETS`) are assets (`assets:/dictionaries`), copied by
  `copyDictionaries` into `dataDir()/dictionaries`, where `SpellChecker` looks anyway; the first start takes the
  tablet's language for spelling (`android/spellLanguageChosen`). The CMake block copies
  `packaging/android/package` into `<build>/android-package` and adds the assets there. The writing tools (Name
  Generator, Scratch Pad, Text Statistics), both importers (Word 97-2003, web pages) and the Markdown exporter are
  libraries in the APK: their targets get `LIBRARY_OUTPUT_DIRECTORY <build>/apk-plugins`, which is the app target's
  `QT_ANDROID_EXTRA_PLUGINS` (androiddeployqt copies `.so` files of that folder into `lib/<abi>`); `QB_APK_PLUGINS`
  lists them. **An APK keeps its libraries uncompressed inside itself** (not unpacked): Qt names the folder
  `<apk>!/lib/<abi>/` in `QT_PLUGIN_PATH`, lists it through its own file layer and loads from it;
  `PluginManager::searchDirs()` adds that folder and `load()` takes only `libqb-*.so` and `libmarkdown-exporter*.so`
  from it (seen working, runs 19 and 20: five plug-ins loaded). No plug-in needs symbols of the program (checked
  with `nm -u`). `installPackage` and `integrate` are hidden (`startTablet`).
- **https** (`packaging/android/android-openssl.sh`): Qt's only TLS on Android is its OpenSSL plug-in, which loads
  `libcrypto_3.so` and `libssl_3.so` from the APK. OpenSSL 3.5.9 from its own archive (SHA-256 pinned), built with
  the NDK through two targets written into its `Configurations` (`qbandroid-arm64`, `qbandroid-x86_64`:
  OpenSSL's Android targets plus `shlib_variant => "_3"`; make variables do not rename the libraries, run 21),
  `-Wl,-z,max-page-size=16384`; `-DQB_ANDROID_OPENSSL=<prefix>` -> `QT_ANDROID_EXTRA_LIBS`. The manifest asks for
  `INTERNET` (the import of a web page; nothing else connects). `startTablet` logs whether https works.
- **Saving when Android puts the app away** (`saveAllNow`, on `applicationStateChanged` away from Active): mind maps
  and `Project::save`, `saveFailed` on failure. Seen in the log of runs 19 and 20. Qt draws once more while Android
  takes the surfaces ("Failed to make context current" right after; harmless there).
- **Fingers for the right mouse button** (`MobileTouch.cpp`): a finger that rests `kMenuMs` (500 ms) without moving
  and goes up sends a `QContextMenuEvent` to what is under it (0 ms later, not while a popup is open); not on
  buttons, combo boxes, sliders, spin boxes, menus, splitter handles; not in a text that can be typed in
  (`WA_InputMethodEnabled`, but lists and trees also set that while their current line can be renamed: they do get
  the menu). In such a text Android's long press selects the word, and a tap on selected text opens the text's
  menu (`onSelectionOf`). Qt's own switch for a right click on a long press
  (`QT_ANDROID_ENABLE_RIGHT_MOUSE_FROM_LONG_PRESS`) is not used.
- **Files and folders for other apps** (`MobileOpen.cpp`, Android only, a `Q_OBJECT` in a `.cpp` with its `.moc`):
  `QDesktopServices::setUrlHandler("file", ...)`; a folder of the shared storage opens in the tablet's Files app
  (`content://com.android.externalstorage.documents/document/primary%3A<path>`, type
  `vnd.android.document/directory`), a file goes on to Qt (inside the handler `QDesktopServices::openUrl` reaches
  the platform: Qt's file provider covers the whole shared storage). Not seen working yet.
- **License list** `resources/licenses-android` (`packaging/android/collect-licenses-android.py <extra>`: made from
  the Windows list (since Android 0.109.0, item 370: from the list itself) and checked against Qt's own list of the parts of its Android build, the SBOM
  `<Qt>/sbom/qtbase-6.12.0.spdx`, kept by the workflow as `qt-sbom.txt`; `gradle-dependencies.txt` names the Java
  libraries). `packaging/android/android-resources.py` writes `<build>/resources-android.qrc` at configure time
  (`QB_RESOURCES_QRC`). `MainWindow::aboutText()` has an Android text inside `Q_OS_ANDROID`. For a release:
  `openssl-3.5.9.tar.gz` must go to `third-party-sources`.
- **APK checks** (`android-ci.sh`): the permissions are exactly INTERNET, MANAGE_EXTERNAL_STORAGE and (up to
  Android 10) READ/WRITE_EXTERNAL_STORAGE; the plug-ins, OpenSSL and the dictionaries are in the APK.
- **Emulator steps**: A (the question: tap its first button at 725 x 510, `appops set --uid <pkg>
  MANAGE_EXTERNAL_STORAGE allow`, Back), M (menus by finger), K (`input keycombination 113 59 30` = Ctrl+Shift+B, a
  backup in Documents/Quillbinder/Backups: seen), P (a typed word, Home at once: the word on the shared storage;
  run 20: not found, cause open), O (Show Project in File Manager; its place in the menu was a guess, run 20 missed).
- **The system test on Android** (`tests/android`, `packaging/android/android-system-test.sh`,
  `.github/workflows/android-system-test.yml`, results on the pre-release `android-st`): the Linux system test's
  program built as an app (`qb_system_test`, id `...quillbinder.systemtest`, with `-DQB_TEST_SWITCHES=ON
  -DQB_ANDROID_SYSTEM_TEST=ON`), started once per case by the script: `pm clear`, the access given by `appops`,
  the arguments written to `/sdcard/Download/qbst/next-args.txt` (**Qt takes arguments from the start request only
  in an app built for debugging**), the output into `QB_CS_LOG`, the case's folder on the shared storage, a time
  limit of four times the Linux estimate, then `--verify`. `system-test-run.txt` says what a push to
  `android-st/...` runs (shards, cases, profile); `system-test-skip.txt` names cases a tablet cannot run.
- **Pitfalls of this job**: a new run of `android.yml` deletes the old run's files at its start (run 20's pictures
  and APK were lost by pushing first); `grep -c` ends with 1 when it counts 0 (it broke an `&&` chain); `m12` cannot
  run in the session (it needs the add-on packages); Qt's `QJniObject` calls swallow Java exceptions (use
  `QJniEnvironment` by hand to see a refused `startActivity`); the JNI parts are syntax-checked on Linux with
  stand-ins (`/home/claude/stub/android-jni-stub.h` in the session: not in the repository).
- **Not done yet**: audio and video, recording (record only), crash reports, the runs' open points above, the
  system test's first results, the release (the app's permanent id, the signing key, the name: the writer's).

## Android trial build (port, A0, 2026-11-14)

The first Android build: the program as it is (the Widgets window, no minimal interface yet), as an APK for tablets.
It runs parallel to Linux, as Windows does (working rules, section 9): its own workflow, scripts and results;
nothing the Linux or Windows build compiles, packs or tests changed.

- **Workflow** `.github/workflows/android.yml` (a push to `android/**`; `[skip ci]` starts no run,
  `[no-emu]` leaves the start check out). Runner `ubuntu-24.04`. Results on the pre-release **`android-ci`**
  (`summary.txt` first; the notes say `status=running`, `stage=emulator`, then `status=done result=... emulator=...`).
  Times: Qt install 2 min the first time (then cached), the APK 3 min with warm caches (11 min the first compile),
  the x86_64 build 1 to 4 min, the emulator stage about 10 min.
- **Tools** (Qt 6.12's documentation, checked 2026-11-14; since Android 0.93.2 NDK r30, 30.0.16248370): NDK r27c
  (27.2.12479018, installed with sdkmanager; the runner carries 27.3, 29, 30), JDK 21 (`JAVA_HOME_21_X64`), SDK platform 36, build tools 36.0.0; Gradle 9.5.1 and
  the Android Gradle plugin 9.2.1 come from Qt's own templates.
- **Qt** (`packaging/android/android-qt.sh`): aqtinstall 3.3.0, `install-qt linux desktop` (the tools) and
  `install-qt all_os android 6.12.0 android_arm64_v8a|android_x86_64 -m qtpdf qtimageformats` into one folder.
  aqtinstall is patched first: Qt PDF for Android is in `all_os/extensions/qtpdf/6120/qt6_6120_<abi>/`, aqtinstall
  looks in `.../6120/android_<abi>/`.
- **Build** (`packaging/android/android-ci.sh <results> [abi]`): Hunspell 1.7.5 from source with the NDK's compiler
  (`android-hunspell.sh`, archive SHA-256 pinned), then CMake with Qt's toolchain file
  (`-DCMAKE_TOOLCHAIN_FILE=<qt android>/lib/cmake/Qt6/qt.toolchain.cmake -DQT_HOST_PATH=<qt gcc_64>
  -DANDROID_SDK_ROOT -DANDROID_NDK_ROOT -DQT_ANDROID_SIGN_APK=ON`), 16 KB pages
  (`-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON` and `-Wl,-z,max-page-size=16384`), no tests, tools or add-on plugins;
  targets `quillbinder` and `quillbinder_make_apk`; the APK is `build-android-<abi>/android-build/quillbinder.apk`.
  Signing: Qt's androiddeployqt reads `QT_ANDROID_KEYSTORE_PATH/_ALIAS/_STORE_PASS/_KEY_PASS`; the key for trial
  builds comes from `packaging/android/android-trial-key.sh` (a kept key named by `QB_ANDROID_TRIAL_KEYSTORE`, or a key
  made for the run alone; never for a public APK).
- **CMakeLists.txt**: everything for Android is inside `if(ANDROID)`, and **after `project()`**: before it CMake does
  not know yet that it builds for Android (`ANDROID` is set by the toolchain; run 3 had Qt's default app id for
  that). `qt_add_executable` instead of `add_executable` (the program becomes a library the app's Java part
  loads); app id `io.github.shelin_boop.quillbinder.trial` (`QB_ANDROID_PACKAGE`; the public id is not decided),
  version code `major*100000000 + minor*100000 + patch*1000 + build` (`-DQB_ANDROID_BUILD`, the workflow's run
  number), Android 9 (API 28) to API 36, runtime id `android-qt6.12-r1`. No `install(TARGETS)` on Android (CMake
  refuses it for a module library), no pkg-config there (it finds the build machine's Hunspell), no
  `/opt/qt` prefix.
- **Package files** `packaging/android/package`: `AndroidManifest.xml` is Qt 6.12.0's template without the
  `INSERT_PERMISSIONS` line (the app asks for no permission; Qt would add the internet permission for Qt Network)
  and with `android:allowBackup="false"`; compare it with Qt's template when the Qt version changes. Launcher icons
  from `resources/app/quillbinder.svg`.
- **"Not on Android" guards** (Qt defines `Q_OS_LINUX` on Android too): `CrashGuard.cpp` is off and
  `CrashGuardOther.cpp` on (no `<execinfo.h>` before Android 13); no glibc version in System Information
  (`CrashDialogs.cpp`); `fontfaces::separate()` does nothing (`FontFaces.cpp`); `platform::packagePlatform()` is
  `android-arm64` (a package made for Linux is refused). `main.cpp` on Android: `Qt::AA_DontUseNativeDialogs`
  (Android's file picker gives `content://` addresses, no folders) and `Qt::AA_DontUseNativeMenuBar` (Qt hands a
  native menu bar to Android's options menu, which Android shows nowhere).
- **Checks of the APK** (in `android-ci.sh`, 11): app id, version code, API levels, the app's name, one ABI, no
  permission but androidx's own, the program's library, Qt's libraries and platform plugin, the signature
  (certificate of the trial key), `zipalign -c -P 16`, every library's LOAD segments at 16 KB.
- **Start check** (`android-emulator.sh`): the x86_64 APK on an emulated tablet (system image
  `android-34;default;x86_64`, 1472 x 920 at 160 dpi: a 12.7-inch tablet's 2944 x 1840 in its own units), KVM, the
  runner's disk freed first (the emulator refuses to start with little room). Steps with `adb shell input`, each
  followed by "does the program still run"; pictures `emu-*.png`, the log `emu-logcat.txt`. A menu is closed with a
  tap beside it, not with Esc (Esc leaves the menu bar waiting for letters: run 7 typed into the menus).
- **Where the program keeps things on Android** (Qt 6.12, Android 11 and later): `QStandardPaths::DocumentsLocation`
  and `GenericDataLocation` are the app's own folders on shared storage
  (`/storage/emulated/0/Android/data/<app id>/files/Documents` and `.../files`), which need no permission and are
  deleted with the app; `HomeLocation` is the app's private `files`, settings are in `files/settings`. On Android
  9 and 10 the same calls name the public folders, which need a storage permission the APK does not ask for.
- **Found on the emulated tablet** (Android 14): the program starts, shows the first start's window and the welcome
  project, takes typed text; the window shrinks to the room above the on-screen keyboard; a long press selects a
  word with Android's handles and its Cut / Copy / Select all bubble; menus open by finger; Qt's own file window
  works.
- **(Guarded since trial build 18: see "Android: new windows with the keyboard at work ..." below; what follows is
  the fault as it was found.) Qt 6.12.0 ends the program when a window is first drawn while Android's input method is
  in a call into the program** (`qFatal("Failed to acquire deadlock protector for QAndroidPlatformOpenGLWindow::eglSurface()")`,
  qtbase `src/plugins/platforms/android/qandroidplatformopenglwindow.cpp`; the same line is in 6.10 and 6.11, 6.8
  returns without it). Every Qt window on Android is drawn through OpenGL, and its Android surface is made at the
  first drawing, which needs Qt's "deadlock protector"; a call of the input method (QAndroidInputContext's
  `runOnQtThread`) holds the same protector while it waits for the program's thread. Showing a window changes the
  focus, Qt tells Android (hide or restart the keyboard), the input method answers with calls, and when one of
  them is on its way at the first drawing, Qt aborts. Seen on the emulated tablet, always after a tap into the
  text (the input method active): File > Open Project (run 8), the File menu itself (runs 6, 10, 11). How often
  differs from run to run: in run 8 the File menu opened 9 of 9 times with the keyboard up, in run 11 it ended
  the program 3 of 3 times (also the first time, though the menu had been open before the tap into the text).
  Before the first tap into the text the menu opened in every run. Not known: a real tablet, a hardware keyboard.
  Two guards in the program were tried and taken out: answering the waiting calls and waiting a moment before the
  window is shown made it worse (run 9, 16 of 22 steps); keeping the protector from the show event to the first
  paint event helped only in part (run 10: menus 6 of 6, then 9 of 12 steps ended the program).
  `QtAndroidPrivate::acquireAndroidDeadlockProtector()` / `releaseAndroidDeadlockProtector()` are exported from Qt
  Core (qjnihelpers_p.h). Qt's branches `6.12` and `6.12.1` have this part rewritten (no protector in
  `eglSurface()`); 6.12.1 was not released on 2026-11-14.
- **Not done in A0** (the plan's later steps): the minimal interface, projects on shared storage with "All files
  access", saving when Android ends the app, crash reports, dictionaries in the APK, fonts, printing and PDF,
  licenses for the APK, tests on a device, the public APK with its permanent app id and key.

## Android: toolbar rows that fit, fingers (2026-11-14, the build after A0)

Reported from the trial build on tablets: the toolbars tend to run over the screen's edges; a third row that
arranges them could help, on small screens the Themes toolbar could be left out, and swiping and zooming with
fingers were asked for.

- **Where the code is.** `src/android/` (`Mobile.h`, `MobileBars.cpp`, `MobileTouch.cpp`): in none of the libraries;
  `target_sources` adds it to the program inside `if(ANDROID)`. `main.cpp` (inside `Q_OS_ANDROID`) calls
  `mobile::installTouch()` after `zoom::install()` and again after `w.show()` (the filter installed last is asked
  first: the second call puts it before the filters the window made), then `mobile::fitToolbars(&w)`. Both use only
  what the shared code offers from outside (`BarDock`'s public functions, the commands' actions by object name,
  Ctrl + wheel events): no shared file changed for them.
- **Toolbar rows** (`MobileBars.cpp`, class `BarFit`, a child of the window named "mobileBarFit"). A row of the top
  or bottom edge keeps its toolbars while they fit the window's width (`GripBar::naturalWidth()` + 2 each; a toolbar
  that is switched off needs nothing), the rest goes before the toolbars of the next row, and so on (a third row
  and more). More than three rows at the top: the Themes toolbar is switched off through its own switch
  (`toolbars::barCommand(Bar::Themes)`; `window/mobileThemesOffForRoom`) and on again when three rows are enough
  with it; a writer who switches it on while it is off for room keeps it at every width
  (`window/mobileThemesKept`); one the writer switched off stays off. It runs at the start, on the window's
  resize, when a toolbar is shown, hidden or changes its contents, and after `BarDock::placesChanged`. The rows the
  writer has (the standard ones, a drag, Reset Toolbar Places) are kept in `window/mobileBarRows` and are what a wider
  window gets back; `window/barRows` (the place keeper's) holds the rows as last fitted. A row that changed starts
  without free space between its toolbars. What the toolbars need on Linux with the Fusion style (px): Main 245,
  Themes 336, Search 393, Tools 259, Style and font 484, Character 327, Paragraph 300, icons 410: the second row
  alone needs 1,521, so a 1,472 px tablet has three rows.
- **How a touch reaches the program** (Qt 6.12 Widgets, read in Qt's source): Qt sends the touch to the window
  (application event filters see the `QTouchEvent` with the `QWidgetWindow` as receiver; a widget gets it only with
  `WA_AcceptTouchEvents`, which none of the program's has). Unaccepted, Qt makes mouse events of the first finger
  (`QGuiApplicationPrivate::processTouchEvent`); they name the touch screen as their device
  (`pointingDevice()->type() == TouchScreen`), which is how `MobileTouch.cpp` tells a finger from a mouse, a touch
  pad or a pen. Before a press at a new place Qt sends a move without buttons. Qt gives the keyboard focus in
  `QApplication::notify` before any filter sees the press (only for spontaneous events: the press this code sends
  later gives none, and needs none). Qt takes every press of a finger within 400 ms of the one before for the
  second half of a double click, wherever it is (it compares the place with the new touch's own).
- **Fingers** (`MobileTouch.cpp`, class `Fingers`, a child of the application named "mobileFingers"). A press of a
  finger inside something that scrolls (the viewport of a `QAbstractScrollArea` with a range, or any text, list or
  tree) waits (`Pending`). Moved 12 px within 300 ms: the nearest view that can scroll that way follows the finger
  (`Scroll`; a list one way at a time, other views both ways; a throw when the finger went up moving: the speed
  of its last 100 ms, none after 40 ms of rest, slowing by `exp(-t / 0.35 s)`); the widgets get neither press nor
  release, so no cursor is set and no keyboard comes. Nothing scrolls that way: in a text, a list or a tree
  nothing happens (`Swallow`), elsewhere it is a mouse drag (`Pass`: a slider on a page of controls). Gone up
  where it came down: the press that waited, then the release (a tap). Rested 300 ms: the press is sent and what
  follows is a mouse drag. A finger put on a running view stops it and clicks nothing. A double click is passed
  on only within 30 px of a tap that reached a widget. Lists and trees are set to scroll by pixels when they are
  shown; a `QPlainTextEdit` scrolls by lines. Two fingers (seen in the touches themselves): the ratio of their
  distances becomes whole notches of Ctrl + wheel for the widget that was between them (seven for twice as far
  apart, the same back), which `ui/Zoom.cpp` and the mind map's own zoom take; nothing of it is a click. A second
  finger beside one that already drags as a mouse starts no zoom. One log line per touch, category `qb.fingers`
  ("fingers: swipe, scrolled ...", "tap after ...", "rested ..., pressed", "two fingers, n steps of zoom"); the
  emulator script lists them in `emu-summary.txt`.
- **Times are the events' own** (`QMouseEvent::timestamp()`, when the touch happened), not when the program got to
  them; and when the 300 ms are over, the rest is only taken for one after 20 ms more, in which input that
  already waits is handled (timers come before input in Qt's loop). Without this a swipe was taken for a rest
  when the program was busy.
- **What Qt does not do on Android** (`qwidgettextcontrol.cpp`: the text control starts without
  `Qt::TextSelectableByMouse` there): a drag over a `QTextEdit` selects nothing and a double tap selects no word,
  mouse or finger. Selecting is Android's own: a long press selects the word and shows the handles
  (`QAndroidInputContext::longPress`, started by Java's gesture detector; it does not come through the filter and
  works as before, seen in run 14). The on-screen keyboard is asked for only by `QTextEdit::mouseReleaseEvent` and
  `keyReleaseEvent`.
- **Preview test** `tests/mobile_tests.cpp` (`qb_mobile_tests`, 44 checks; in `tests/CMakeLists.txt` inside
  `if(QB_MOBILE_PREVIEW)`, a variable no `option()` declares, so it is off unless cmake gets
  `-DQB_MOBILE_PREVIEW=ON`; in no test run of Linux or Windows and not in `tools/run-all-tests.sh`): the main
  window at 1472, 1280, 1178, 960, 920 and 808 px with the rows worked out a second time in the test, the Themes
  toolbar's part, the writer's own rows, Reset, a toolbar switched off; fingers with Qt's touch test events on
  the editor, the binder, a list, a plain text, a page of controls, a combo box. Pitfalls of such a test: every
  touch event must name every finger that is down with its place (`stationary()` of a new sequence object has
  the place 0,0); touches less than 470 ms apart become double clicks; a drag and drop started by a simulated
  finger blocks the test (`QDrag::exec`); `QB_MOBILE_TRACE=1` prints the mouse events the editor gets. The
  window's smallest size is 808 x 491 px.
- **Emulator steps** (`android-emulator.sh`). B: `adb shell wm size 1280x800`, `800x1280`, `reset` (the running
  app's window gets the new size; one unit per pixel on that tablet). F: raw touch events as root (`adb root`,
  `sendevent` on the device named "virtio_input_multi_touch_1", protocol with slots, places scaled to its maximum
  32767): two fingers apart on the text, swipes up and down on the then longer text, sideways, over the binder, two
  fingers together. `adb shell input swipe` is of no use: its first move came 428 ms after the finger came down
  (a resting finger, and the program said so), and after it the keyboard is up and later swipes land on it.
- **Run 14 on the emulated tablet** (Android 14): three rows at 1280 x 800, four rows without the Themes toolbar at
  800 x 1280, the two rows back at 1472 x 920; two fingers 8 steps in and 8 out (the picture as before); the
  swipes scrolled 193 px up and back with no keyboard; sideways and over the short binder nothing; taps, the File
  menu (also with the keyboard up, four times) and the long press as before; File > Open Project, Compile and
  Print Settings ended the program 3 of 3 times (Qt 6.12.0's abort, see above; in runs 12 and 13 it also hit the
  File menu, 7 of 7 steps, after the keyboard had come up early).
- **The result release as a draft** (run 14): `gh release create` left `android-ci` as a draft, which nothing reads
  by its tag (`releases/tags/android-ci`: 404). The workflow now runs `gh release edit android-ci --draft=false`
  after making it and at the end. A session cannot edit releases; it reads a draft through its id from the
  releases list (`gh api 'repos/.../releases?per_page=8'`).
- **Not done, not checked**: a real tablet (the writer's); the throw on the emulator (raw events are too slow for
  one; in the preview test it works); a drag and drop by a finger that rested; two fingers on the corkboard and
  the mind map; an 11-inch tablet held upright has 800 units and the window needs 808 (the right edge is cut by
  8); toolbar buttons are as small as on a desktop; the on-screen keyboard still covers a third to a half of the
  window (the plan's minimal interface).

## Android: new windows with the keyboard at work, a text's handles, lines between panes (2026-11-14, trial build 18)

Reported from build 15 on tablets: menus close as described; the text's handle is drawn in front of everything
(in the bookmarks it scrolls over the windows above, and it covers the text it may select); and the sizes of
the panes need a way to be changed with a finger (the widths of the binder, the editor and the inspector, the
inspector's parts and so on).

- **Where the code is.** `src/android/MobileWindows.cpp` (Android only: it needs `QNativeInterface::
  QAndroidApplication` and Qt's private headers, so `Qt6::GuiPrivate` is linked to the program inside
  `if(ANDROID)`; not in the preview test), `MobileHandles.cpp`, and the part "the line between two panes" of
  `MobileTouch.cpp`. `installTouch()` sets all of it up (`installHandles()`, on Android `installWindowGuard()`):
  `main.cpp` did not change. `Mobile.h` declares `installWindowGuard()` for every system (the header includes no Qt
  header, so `Q_OS_ANDROID` is not known in it: run 16 failed to compile for an `#ifdef` there).
- **The fault of Qt 6.12.0, in full** (read in Qt's source and seen in the logs: "locked by
  'QAndroidInputContext::runOnQtThread()'"). A window's Android surface is made at its first drawing:
  `QRhiBackingStore::flush` makes the window's drawing engine (`QPlatformBackingStore::createRhi`), and the engine's
  making (`QRhiGles2::create`) makes its context current **on the window** -> `QAndroidPlatformOpenGLWindow::
  eglSurface()` -> `createSurface()` and a wait for Android's own thread, for which it takes Qt's one lock
  (`QtAndroidPrivate::AndroidDeadlockProtector`, not reentrant) and `qFatal`s when the lock is taken. Every call of
  the keyboard program (`QtInputConnection` -> `runOnQtThread`) takes the same lock on Android's own thread and
  waits for the program's thread (BlockingQueuedConnection to the input context's `safeCall`). A new window changes
  the focus, Qt hides or restarts the keyboard, the keyboard program answers with calls, and the program's thread is
  busy painting the new window (about 200 ms on the emulator): the call waits, `eglSurface()` finds the lock taken.
- **The guard** (`WindowGuard`, a child of the application named "mobileWindowGuard", an application event filter).
  At a window's `QEvent::Expose` or `Paint` (receiver a `QWindow`, exposed, OpenGL surface, property
  `qbSurfaceMade` not set; Qt draws a window only after its expose event): (1) a context of the window's format
  is taken (`contextOf`: one `QOpenGLContext` per `QSurfaceFormat` is kept for all windows; a window that has a
  drawing engine already, after the app came back from out of sight, gives its engine's context:
  `QRhiGles2NativeHandles`); (2) a piece of code is run on Android's own thread
  (`QNativeInterface::QAndroidApplication::runOnAndroidMainThread`) that reports "standing" and waits for "go";
  until it stands, the program's thread answers the keyboard program's waiting calls
  (`QCoreApplication::sendPostedEvents(<input context>, QEvent::MetaCall)`, up to `kStandMs` = 1000 ms; seen: 4 to
  433 ms); (3) "go", and at once `context->makeCurrent(window)`: `eglSurface()` takes the free lock and makes the
  surface; Android's thread stands still `kParkMs` = 12 ms longer, then makes the surface, and calls of the
  keyboard program meanwhile find the lock taken and return at once (as Qt means them to). Afterwards
  `m_androidSurfaceCreated` is true and `eglSurface()` never takes the lock for that window again. The property is
  cleared when the platform surface is destroyed and for all windows when the app goes out of sight
  (`applicationState <= Hidden`: Qt destroys every surface then). The guard holds no lock: when Android's thread
  does not stand in time, the window is drawn as without the guard (the log says "DID NOT STAND STILL").
  **Not through the window's own engine from the start**: `createRhi` itself is the call that makes the surface
  (see above) and takes milliseconds (a context is made); it must happen after the surface exists. The kind of the
  surface (EGL configuration) comes from the first context's format, and Qt chooses a context's kind by its format
  alone (`QAndroidPlatformIntegration::createPlatformOpenGLContext` sets 8 bits per color for all): the kept
  context of `window->format()` gives the kind the engine's would have given, and the engine's later context fits
  it (the script counts `eglMakeCurrent failed` and the like: 0).
  **Take the file out with the Qt version that has the fault repaired** (Qt's branch 6.12: `eglSurface()` without
  the lock; 6.12.1 was not released on 2026-11-14).
- **Handles** (`Handles`, "mobileHandles"; Qt's public interface only). Qt's Android part shows the drop under the
  cursor and the two handles of a selection as windows of their own above everything
  (`QAndroidInputContext::updateSelectionHandles`, at every `cursorRectangleChanged`); it never asks whether the
  cursor can be seen, it shows the drop at every touch of the focused text (`touchDown`), and every cursor movement
  gives it 4 more seconds. What the filter does: it answers Qt's `QInputMethodQueryEvent` for `Qt::ImHints` (sent
  to the focus widget; the widget answers first, re-sent under a guard) with `Qt::ImhNoTextHandles` added while
  the handles should stay away, worked out at that moment from the widget's own answers (cursor and anchor
  rectangle, `Qt::ImInputItemClipRectangle` = the part of the widget that can be seen): no selection: the cursor
  out of sight, or no tap lately; a selection: both ends out of sight. Qt then hides the handles but keeps its own
  state, so they come back when the hint is gone. The drop under the cursor is allowed by a finger's press that
  reached the focused text (a tap, or a finger that rests), for `kCursorHandleMs` = 3000 ms (started again by
  every cursor movement, so the drop can be dragged), and sent away by typing, a key, a swipe or two fingers
  (`handlesAway()` from `MobileTouch.cpp`), a change of focus. **Typing** is told from the keyboard program's
  housekeeping by the event's shape (`m_marked` = the last preedit): Android's keyboards mark the word at the
  cursor about a second after a tap (preedit = the word, replacing itself) and hand it back unchanged when the
  cursor leaves it (commit = the preedit): neither is typing (run 17 took the mark for typing). After a change of
  the allowance Qt is nudged with `QInputMethod::update(Qt::ImCursorRectangle)`. **The text's place**: when a
  widget the focus widget stands in moves or changes size (the main text is moved as a whole inside
  `TextColumnView`), `QInputMethod::setInputItemTransform` is called as `QWidgetPrivate::updateWidgetTransform`
  does for the widget's own moves (a 0 ms timer, once per turn of the loop): the handles follow the text.
- **Lines between panes** (`MobileTouch.cpp`). A press of a finger on or within `kDividerReach` = 18 px beside a
  visible `QSplitterHandle` of the touched window (`dividerNear`: the nearest; `findChildren` at each press)
  waits like a press in a list (also one on a widget that otherwise gets its press at once: `m_plain`). The first
  move decides: across the line (`across`: sideways for a standing line) -> mode `Divider`: the handle gets a
  press at the finger's first place, the moves and the release as mouse events (`toDivider`; the place inside the
  handle may lie beside it, `QSplitterHandle` goes by the screen place, so the line does not jump); along the
  line: as without the line (a swipe scrolls; a widget that would have got the press at once gets it now and the
  finger drags as a mouse, e.g. a scroll bar); a tap goes to what is under the finger; a finger that rested moves
  the line too. No handle is made wider (a splitter's saved state holds the handle width).
- **Preview test** `qb_mobile_tests`: 66 checks (22 new: the hints after a tap, a marked word, a typed letter, a
  key, a swipe, three seconds, a selection scrolled out and back, the place told to Qt; lines moved from both
  sides, along the line, a tap beside it, after a rest, 60 px away, a lying line, the binder's edge in the
  program's window). A `QInputMethodEvent` sent to a `QTextEdit` in a test changes its text: mark exactly the
  word at the cursor and hand it back.
- **Emulator steps** (`android-emulator.sh`): D1 to D6 (the binder's edge, the inspector's edge, the line under
  the synopsis, each moved and back, by raw touch events; the log line "the line between two panes moved by n
  px"), S7 (every menu of the menu bar once with the keyboard up), H1 to H5 (pictures: the drop after a tap, gone
  after a letter, a selection's handles, none while the word is scrolled out of the pane, back with the word),
  S6 as before. The summary lists "new windows: surfaces made ahead ..." and the handle's log lines. A menu is
  closed with a tap at 1050 x 300, right of where the menus reach (run 17: a tap at 700 x 330 chose Help > System
  Information, and that window covered all later steps).
- **Run 18 on the emulated tablet** (Android 14, commit 18c71d5): the program ended 0 times (runs 12 to 14: at
  every menu or window opened with the keyboard up); 16 windows opened with the keyboard at work (the File menu
  three times, nine other menus, a long press and the menu, Open Project, Compile, Print Settings), 21 surfaces
  made ahead, Android's thread stood still every time (after 4 to 433 ms), no context that did not fit; six lines
  moved; the pictures of the handles as described.
- **Not done, not checked**: a real tablet (the writer's); how the handles look at a tablet's pixel density (the
  emulator has one unit per pixel); the size and look of Android's handles (they come from the app's Android
  theme, `textSelectHandle...`; not changed); a selection of which only one end is in sight keeps both handles;
  the edges of table columns (outliner, header views) are as thin as on a desktop; no sign shows where a line
  between panes can be taken; the guard with a hardware keyboard or another keyboard app; windows that are no
  widget's (none in the program).
