# Test suites: what each one checks

Moved out of `CLAUDE.md` on 2026-11-15 (the index there lists every file); sections newest first. Search with grep and read only the section a job needs. A job adds its notes here as a new section at the top.

## Other letters than on this machine (2027-01-01)

- GitHub's machine has no Inter, so the program's letters there are DejaVu Sans: smaller lines, wider words. Three checks of 0.116.0 about sizes failed only there. To see it here, switch Inter off for one run, with `FONTCONFIG_FILE=<file>`:
  `<fontconfig><include ignore_missing="yes">/etc/fonts/fonts.conf</include><selectfont><rejectfont><pattern><patelt name="family"><string>Inter</string></patelt></pattern></rejectfont></selectfont></fontconfig>` (`fc-match sans-serif` has to answer DejaVu Sans).
- Run every new suite with a window in it once this way before the complete run. A size in a check is a multiple of the font's height, or it is the program that has to keep it (a button for a finger: `setMinimumHeight`).

## S-W01: Redo by the menu did nothing, without a word (2027-01-01)

- Seen once on GitHub (no step was lost: all were still there to be done again), and in 2 of about 300 runs here. `chooseMenu()` (`cs_common.cpp`) clicks the menu bar by an event, which leaves the pointer where it is, on the entry chosen last. An entry whose text has another width has its middle some pixels beside that, and a click less than
  10 pixels (`startDragDistance()`) from where the pointer stood when the menu opened only closes it (`QMenuPrivate::hasMouseMoved`); `chooseMenu()` says true all the same. To see it every time: `QCursor::setPos()` 5 pixels beside the entry before the call. A hand comes from the menu bar, so no writer meets it.
- S-W01 moves the mouse to the menu bar before each choice. To do with the next version: the same in `chooseMenu()` itself, where all cases have it (a change there needs every case once more).

## v0116h (0.116.0: the server is the main one of a project that was put on it)

- In Linux's line only: it needs the real server program. This line's code is tried against it on a PC build (`/mnt/project-files/0.115/android/`).
- `qb_v0116h_tests` (xvfb, `QB_V0116H_PART=back|alone|sides|sleep|choice|much|locks`, 110 checks, about seven minutes in all): the real server program, a PC and a tablet as processes of their own (in "choice" and "much" the PC is this program). A device that is gone: its process is killed; asleep, or a server without a connection: SIGSTOP.
  `QB_TEST_ALONE_MS` (in the server) makes the two minutes eight seconds, `QB_TEST_HANDBACK_MS` in a device holds the giving back up, so that there is time to switch it off. "much" makes more than 500 changes: the server compares the whole list then.
- **Programs of an earlier version beside new ones:** `QB_TEST_NAS_PROGRAM=<server>`, `QB_TEST_DEVICE_PROGRAM_DESK` and `..._TABLET=<qb_v0115h_tests or qb_v0116h_tests of that version>`. With an old tablet or an old server all parts but "alone", "sides", and "sleep" (they need the new server) have to pass; with an old PC only "back".
- The server's page can say "This server hosts it" for a moment after a start although another device hosts by then: it is what the server knew. Wait for `World::back()`, which also asks the devices.
- The older suites that need time with the PC as the host hold the giving back up (`QB_TEST_HANDBACK_MS`).

## v0115j, and A-W09's new questions (0.115.0: joined projects that do not open, the locks of the server)

- `qb_v0115j_tests` (`QB_V0115J_PART=gone|damaged|nokey|windows`, about 20 s): this process is the tablet, with its main window; the PC is a process of its own. "windows" makes the pictures of the list and of the four questions, in both languages.
  On a tablet the PC is a second process that is spoken to, as in `v0113s`; Android's freezer of cached apps is off for it.
- **A-W09** has the server's question about other locks (`change`) twice, with **Don't Allow** and with **Allow**: it names every device and is the longest of them.
- `qb_v0115n_tests` is in Linux's line only: it needs the real server program. It covers `src/core/collab/ServerLocks.*` and `ServiceVault.cpp`, which hold what a device does with the server's questions.

## v0115t (0.115.0: the table of contents of a Word file)

- `qb_v0115t_tests` (xvfb, about 5 s): the entries that stand in Word's field before an update (names, levels, links and their bookmarks, nothing beside them), the styles `TOC1` to `TOC6`, the outline levels (own styles in, the book's name on its title page out), one level only, no
  contents, no heading; LibreOffice lays the file out and `pdftotext` reads where the lines begin. `compile_checks.cpp` (`wordProblems()`) refuses a link without its bookmark and a bookmark without its end. Not in it: an update by Word itself (done by hand with LibreOffice, 2026-12-31).

## v0115a (0.115.0: the sync server's login)

- `qb_v0115a_tests` (xvfb, about 15 s; the test relay beside the build, as wan2): the key of a login against one example, which `syncserver` holds the server's script to as well; a device of 0.114 that had chosen the official server; the page's fields (a name without a password, the key worked out while the page goes on, nothing of
  the password in the settings, a code, an address without a login, Enter does not close the options); a project's own server; an invitation with and without a login of one's own; the test relay with one login (right, wrong, none); the German page.
- **A-W14** (`cs_hands.cpp`, a 12-inch tablet's screen, limit 5 min): the three fields on the Live Sync page with a finger, wide, in English, and with a pen, upright, in German: typed with the on-screen keyboard, the field above it; Enter keeps the login and not the password; the window for a project's own server.
- On a tablet the relay of `v0115a` runs beside it, started by `packaging/android/android-tests.sh` with the key of the suite's invented login.
- By hand, with a real server: `QB_SYNC_SERVER_LOGIN='<address or address line>|<user>|<password>' qb_v0115a_tests /tmp/shots`. It goes online there with the login, and is refused with a wrong password.
- `tests/server/relay-run.sh` (linux.yml, "server"): the users on a real systemd: the questions at a terminal (`script -qec`), add, new password, remove, the last user, `--remove-code`, `--public` and back, seven users in a row, a server of 0.114 that gets users.

## The hosting goes back to the server, closing without a question (0.115.0)

- `qb_v0115h_tests` is in Linux's line only: it needs the real server program. It covers `src/core/collab/HandToServer.*` and `ClientSession::compareAll`, which are the same files here. Its part "votes" (0.116.0, old votes no longer keep the hosting) covers `Election.*`, `Handover.cpp`, and `Authority.*`; without a server they are tested in `ls6` here. On a PC it runs against this line's code, too (outside the repository).
- `v0114f` has the part `unlike` since then: the same fault between two devices, with an older text, an unknown file beside a missing note, and an older project file.

## v0115b, v0115k (0.115.0: the color buttons of the format bar; the list of encrypted projects and the recovery sheet)

- `qb_v0115b_tests` (xvfb, about 10 s): what the bars of the two color buttons show (`ColorPickButton::setShown`, `MainWindow::updateColorButtons`, `BarState`) in the editor, in the text of an object, for the notes of a mind map, on a dark theme, and without a text;
  a click opens the colors, the one used last in front; closed by a second click, Esc, a click into the text, or writing on, a pen's press that goes on to the bar behind the button, and words of an input method. A real finger and a real pen: A-W13.
- `qb_v0115k_tests` (xvfb, `QB_V0115K_PART=list|letters`, about 25 s): **Remove From the List...** (no file of the project is touched, the access of the device stays, opening the project brings it back);
  words with joined, wide, and unseen signs. (On Linux and Windows it also reads the sheet's PDF, which a tablet does not make.)
- **A-W13** (`cs_hands.cpp`, a 12-inch tablet's screen, limit 5 min): the two color buttons with a finger, wide, in English, and with a pen, upright, in German: the small window stays open after the finger has gone, its colors are
  large enough, a second tap, a tap into the text, a word from the on-screen keyboard, and Android's Back close it, and near the right edge of the screen it is whole.
- **A-W11** has a step more: the five buttons below the list of the encrypted projects at their longest (German, upright, an old version still there), and **Remove From the List...** by hand.

## A shorter system test before a release, the complete one after it (Android 0.115.0, the user, 2026-12-31)

- **What was agreed** for Android 0.115.0: before the release all suites, and of the system test only the cases that touch what the version changes; the complete system test (2 to 3 hours) runs after the release, and a fault it finds is repaired in the next version. Linux and Windows run the
  complete test before. It holds for one version at a time: another one needs the user's word again.
- **The file** `packaging/android/system-test-before-release.txt`: the version, and lines "cases | what of this version they test". Start: `android-system-test.yml`, kind `system`, cases `release` (`plan` puts the names in; 74 cases take about 20 minutes on 16 tablets after the build). A list
  for a version that is not this one's opens nothing, and "release" ends with an error instead of running everything.
- **The gate** (`tools/release-gate.py --before <file> --version <x.y.z>`, `judge_before`) asks first whether the complete test vouches for the source. If not, each case of the file has to have passed on the same software, and so has, by itself, each case that is new or whose text changed since the newest
  complete run of any version, and each that failed on this software in any run. So a failure is not got rid of by taking its name out of the file, and a complete run that found faults is not passed over. The suites have no shorter way.
- **Said openly**: `--notes` writes what ran and what did not, case by case with its title, and `release-android.yml` puts it on the release's page ("What was tested"). After the complete run the same command says "complete": the page is brought up to date with it.
- **Speed goals** (`cs::goal`, the user, 2026-12-31): a goal that is missed while every limit is kept is a line "GOAL" of the case's log and of the tablet's summary, `slow=` in the run's record, and a sentence on the release's page, and no failure. S-F09's 0.5 s (0.75 s) is one; its 1.5 s for each word, the
  limits of the typing gate (G7), and every check of the text stay failures.
- The suite `relgate` checks it, also that the system test knows 72 parts of the hands and every case of the list by its title.

## v0114f (0.114.0: a shared project in the folder of a sync program)

- `qb_v0114f_tests` (`QB_V0114F_PART=names|list|joined|host|before|unlike|off|encrypted|window|cleaned`, about two minutes in all): two devices in one program, each with a service that is stopped and started like the program itself; `put` writes a file as a sync program does, with an old
  time. An older, an unknown, and a missing file, copies beside the files, and an older project file come while the window is closed, open, away from the other device, and while the program does not run, on the device that joined and on the one that shares. "before" takes the
  list away, as at the first start of 0.114. "off" is what the device's own program wrote while Live Sync was off, and what the list lost with its last lines. "window" is the program's own window: OneDrive in the path, the question, a folder that was moved, copied, or is not known.
  "unlike" (0.115.0): the same number on both devices and other files. "cleaned" (0.115.0) is Check and Clean Up below OneDrive, on both devices: `Cloud` is a thread that puts back at once whatever goes.
- On a tablet it also has the windows upright in English and German (`upright-....png`, at most 800 units wide), and the note that waits while another app is in front.
- Not in it: a sync program itself, and Windows, where such a program can hold a file open.

## v0114o (0.114.0, on a tablet: one place for the models, the engines as parts, what is gone)

- Linux's suite with one part of Android's own, `firstStart`, in place of the program updates of the old kind: `installFullAddons` with a folder in place of the APK's, Transcription Model as a part, and the names in `android-ci.sh`. The other parts: a missing, a
  damaged and an unreadable engine, the Add-on Manager, the list of the models, the line with one button, and the words that no text may have any more (the program, the manual, the quick start, the welcome project).
- `android-emulator.sh` takes the AI engine's files away and starts the app again ("the AI engine ... put back" or "FAIL: THE AI ENGINE ..."); the system test's `cs_android2.cpp` (A-R02) and `cs_new0100b.cpp` do it through `putBundledBack`.
  (Since 2026-12-30 as the emulated tablet's root, `su 0`: "run-as" refuses the trial build, so run 52833666080 did not try it.)
- A Python tool that a suite runs on a tablet works on the machine beside it (`host-bridge.py`), which copies the folder the suite runs in there and back; that is the app's own folder, with the
  add-ons in it. So the add-ons' files have new dates after `makePackage`: take a date that is compared later after it, not before (run 52833668999, one failure; seen again here with a bridge that gives those files new dates).
- **A-R01** looked for the button that installs the AI engine, which 0.114.0 has none of any more (system test 52897402904, one failure of the test alone). It checks the line on the page now: the engine is missing, and Repair Parts helps.
  **A-A01** (`loaded`) looked for Download and From Folder beside each model of the Translation Helper; the page has one line with one button now, and From Folder is in the list of the AI models (`v0111i`).
  `tests/android_code_tests.py` compares the object names that the system test looks for with the source, so that such a case is found here and not after hours on a tablet. A name that a case only notes down, or that is Qt's, goes on its list.

## v0114b and v0114a (0.114.0, on a tablet: small backups; a project that was shared before a new setup)

- `v0114b` (`QB_V0114B_PART=packing|beside|trouble|cleaning|unchanged`): Linux's suite; only the look with another ZIP program is left out. "unchanged" opens and closes the program's window about twenty times.
- `v0114a` (`QB_V0114A_PART=who|window|copies|switches`): what Linux checks in `v0113n` (parts `left...`) with the real server program, without it: another device's folder, the window **This Project Was Shared Before** in English and German
  (its pictures; at most 800 units wide, so that it fits a tablet held upright), copies that are shared by nobody, and Live Sync's switches while the options show "This project".

## v0114r (0.114.0: Read Aloud's voices and speed)

- `v0114r` (about 20 s on a PC): the fake engine and a download server of its own (what it was asked for, what it refuses, what it answers later); nothing is asked from the internet. The figures of a reading (`learnSpeed`), the first language with German numbers and an update,
  the voices (page opened, language changed, failed, stopped, beside another download, after the model, Play), the speed line, a reading that measures, the German program.
- With the real engine and model it was tried by hand on Linux (2026-12-30: the English voices come when the page is opened), not on a tablet.

## The machine under the tablet (Android 0.114.0)

- Tablet 5 of the system tests 52897402904 and 52924205903 went away with "The runner has received a shutdown signal", both times about 40 to 45 minutes into **S-E04** (the menu monkey, 32 to 39 minutes in 0.113.0), and took every log with it. The first time counted as GitHub's accident; twice at the same place is none.
  `watch_machine` in `android-system-test.sh` now writes the machine's free memory, the emulator's and the program's memory, and the last line of the running case into the job's own log, which GitHub keeps even then, and ends a case before the memory is used up. S-E04 writes every menu entry it chooses.
- The cause (run 52946039156, S-E04 alone): the monkey closes every dialog, but never closed a **Quick Reference** window. On a tablet each is as large as the screen; after 680 of 2,000 entries it had opened 67, about 45 of them lay over each other, the emulator took 14.8 GB of the machine's
  16 GB, and the program on it 1.7 GB. In 0.113.0 the same seed met **Close All Quick Reference Panels** in time; the menus of 0.114.0 have other entries, so the same numbers choose others. The case now leaves six open and closes the oldest. The same choice on a PC build: 44 windows at once before,
  13 now, the program between 79 and 230 MB, no window or memory that stays. At the end of that run **Focus Mode** did not come for two minutes, with 1.2 GB left on the machine; the next run of the case (52951637945) had 7.5 GB left at its end and went through all 2,000 entries.
- **S-F09** (Co-Op on two tablets) missed its goal, half of the words within 0.5 s, four times in a row in this round (medians 0.62, 0.51, 0.56, and 0.58 s; the limit of 1.5 s was kept, no text was lost), and S-F11's words were slower, too. It looked like a slowdown of 0.114.0 and was none: the apps of 0.113.0
  (run 52688085536) and 0.114.0 (52963462121) ran the case four times each on the same machine, on two machines in the opposite order (probe 52967260523, `android-probe.yml`). The mean of 20 words each: 538 and 506 ms on an AMD EPYC 9V74, 372 and 386 ms on an EPYC 9V45. So the processor that GitHub gives
  decides (an Intel Xeon 8370C was slower still), and 0.113.0 misses the goal in 3 of 4 runs on the slower one, too. What tells the machines apart is in the facts since 0.110.0: Desk gets one key every 110 ms, and half of them came at most 107 to 116 ms apart in 15 runs, all with medians of 0.49 s or less, and 122 to 160 ms in
  25 others, with medians of 0.40 to 0.62 s, 16 of them over 0.5 s. **The goal is 0.5 s where the tablet keeps step with the typing (118 ms at most), and 0.75 s on a slower machine**; the limit of 1.5 s for each word is the same.
- `calm` in `android-system-test.sh` makes S-F09 wait until the machine rests (three times 5 s below 40 % busy, four minutes at most); the start of the second tablet right before the case was the first suspicion, and it is not the reason. The job's log says which processor the machine has, how busy it was, and how much others took of it.
- **Two versions compared** (the workflow `android-probe.yml` of commit e0c1165d, `QB_ST_REPEAT` in `android-system-test.sh`): the numbers of two runs of the system test whose apps are still kept (three days), the cases, and how often. It needs no build and about 20 minutes on two machines, and prints the figures ("fact ...") and what the processors did in the last repetition. The file is
  not in the tree: a new file that the tested commit's `tests/test-only-files.txt` does not name counts as software, and the gate asks for the complete test. It can come in with the next version. Compare on one machine only: the same
  version differs by a factor of 1.5 to 2 between GitHub's machines (S-D05's median: 2.5 and 4.8 ms in two runs of 0.113.0).

## v0114c, v0114s, and A-W12 (0.114.0, on a tablet)

- `v0114c` (**Project > Check and Clean Up...**, `QB_V0114C_PART=sentences|hidden|untouched|copies|trial|rubbish|trouble|limits|later|names|fonts|crash|window`; about a minute on a PC). "hidden" makes four projects with a history by chance (passages taken out, moved, reworded, documents deleted;
  Markdown, RTF, encrypted) and wants every missing sentence in the list and no other; it prints its seed, `QB_V0114C_SEED=<n>` makes the same once more. "untouched" compares name, size, date, and checksum of every file, on a tablet the program's data folder as well, and listens to
  the folders meanwhile, so that a lock that is there for a moment only is noticed. "trial" is a copy of a project that was encrypted before 0.113, changed over, got new words, and is shared, on a device without access. The window runs in a second process for each language, with the way in without an open project (`outside-en`, `outside-de`). "large" (by hand) measures the time.
- The cleanup itself has more parts: `trouble` (a file that cannot be moved, a full disk at each of the lists, a damaged file aside, Stop at 22 moments, another drive), `crash` (the suite starts itself, `crash-child`, and ends without a word at 18 moments; on a tablet the second process leaves no exit code, so it writes down how it ends (`crash-child-ended`; a cleanup that had finished in order was taken for a cut one before), and it gets
  the first one's data folder, `QB_DATA_DIR`, or it is another device), `limits` (what never goes, shared projects, a passage deleted from the collection), `later` (encrypted, decrypted, given other keys, or shared between the cleanup and its undo), `names` (a backup folder behind a link), `fonts`. In `hidden` each project made by chance is cleaned up, compared by a reader of the collection of the suite's own (`collected`), then undone (every byte as before) or deleted for good.
  Every page and question has to fit into 800 units of width (`fits`), and a tap on the date of a backup sets its tick once.
- `v0114s` (about 25 s on a PC): the state's button and the network icons (`LiveSyncPlace`) in all states, English and German, at every third pixel of the binder's width, in the editor's footer, and with a larger font.
  Without the fix (the button as wide as the word of the moment) the place checks fail.
- **A-W12** (`cs_hands.cpp`, a 12-inch tablet's screen): the window of **Check and Clean Up...** with a finger, wide, in English, and with a pen, upright, in German: a look, its four pages, a passage found with the on-screen keyboard, another folder added, the place for the numbers, and (wide) Android's list of recent apps in front while the program looks through 62 backups: it has its result when it is in front again. Then a cleanup by hand: a tick by a tap on the date, the question, the backup is put aside, the undo, the same once more, and deleting for good. At the end the same project through **File > Check and Clean Up a Project...**, chosen with a tap.
  Its first run (system test 52897402904) failed three times, each a fault of the case: the script beside the tablet types small letters, digits, and spaces alone, and skipped "Marta" without a word (it says "NOT DONE" in `st-outside.log` now, and `android_code_tests.py`
  reads the cases for such a step); and the backup folder was set before the project was opened, which reads the settings from their file again, so the look found the backups of the round before.
  In its second run (52924205903) the word was found for the first time, and "nothing cut off" named the cross that empties the search field: a field gives its cross 18 x 14 units, less than the button's own wish. The picture shows it whole; `cutOff` leaves the size of buttons inside a field to the field.
  In the same run A-W10 took the help text that the pen had called over a tick for a part of the window that lies outside of it; `cutOff` looks at the window's own parts alone now.

## v0114t, and A-W11's pictures (Android 0.114.0)

- `v0114t` (a few seconds): the tablet's name with settings and a `device.json` as 0.113.0 wrote them, and Android's flag of the app's window while each window with the six words is open, and after it.
- **A-W11** looks at Android's own pictures (`screencap`): the sheet and the windows for the words are one black area there, and the page of the options after them is not. The pictures of those windows for the eye are the program's own drawing (`shot`).
  `recents-sheet-...` and `recents-options-...` show Android's list of recent apps (the script's step `recents <name>`): the first with an empty page, the second with the options. They are looked at, no check reads them.

## A case that had ended and still counted as hanging (Android 0.113.0, 2026-12-30)

- U-13 (run 52662459041) wrote `END U-13` with 0 failures and was stopped after 670 s as "HUNG". Its process had ended; it had stopped a recording just before, so the stop of `RecordService` was still open, and Android started an empty process of the
  app a second later to hand it over (children-log.txt: "Start proc ... for service"; the stacks show no thread of the program). `run_app` in `android-system-test.sh` now takes a case as ended when the case's own process is gone and its log has the last line.

## v0113k, v0113u, v0113c, v0113d, v0113s, and A-W11: a key for every project, on a tablet (Android 0.113.0)

- `v0113k` (the keys and files, 26 s on a PC), `v0113u` (the windows of the sheet, the words, the devices, copies), `v0113c` (Change Over...), and `v0113s` (up to five devices that let each other in, change a project over and take a device
  away; each device but the first is a process of its own). `v0113n` needs the server's program and stays with Linux.
- `v0113d` (`QB_V0113D_PART=here|elsewhere|gnupg|guide`; about 40 s on a PC): **Help > Encryption of Projects** and **Decrypt a Project...** (`core/DecryptCopy.h`): the copy has the bytes from before the encryption, and the project stays the same to
  the byte; "elsewhere" is a second process without access, and one that ends itself in the middle (on a tablet it leaves no exit code; `child(..., true)`). "gnupg" runs the guide's commands with `gpg`, which a tablet does not have: there it says so and goes on. It compares the English and the German guide, so a sentence for the tablet goes into both.
- **A second process that is spoken to**: `v0113s` tells its devices what to do through their standard input, which an app's process does not have. `QB_CHILD_STDIN=1` (`tests/android/childlauncher.cpp`, `childrun.cpp`): what the
  suite writes goes through a FIFO in the child's folder, its end, too. An app has five second processes, one of them for A-L01, so a suite can have four at a time.
- **Its arguments** go through a file with one line for each. An empty argument was left out and one with a line break became two, so `v0113k` failed on a tablet alone (words typed over several lines, "new words" without a sheet, 2026-12-29);
  the launcher writes them with `\e`, `\n`, `\r`, and `\\` now. Android lost a start of a second process after others had just ended (`v0113s`, "slot 1 did not start within 60 s", every check of the part failed after it): the launcher asks once more after 10, 25, and 40 s, with the arguments, which were taken already.
  In the next run the new process had said that it was there and was gone before the suite spoke to it, without a message. The cause, as far as the cure shows it (run 52549870386, 308 checks clean, no start lost): Android starts the activity of a process that has ended once more when
  the windows above it close; it takes the arguments, and Qt ends the process when the new activity comes into it as well. So a device that is spoken to takes its window off Android's list as it ends (`finishAndRemoveTask`,
  `childrun.cpp`, `end`), and the launcher starts one again that ended before anything was said to it, three times at most. A failed suite's `<suite>-logcat.txt` lists the starts and ends of all second processes at its end.
- A device that is to answer has to be in front (`Far` calls `ChildActivity.toFront` for the suite's own app after each start), because questions come only there. `otherAppInFront(true)` plays another app in front of the suite.
- Waits in `nas_fixture.h` go by `QB_ST_TIME_FACTOR`; `v0113s` has twice the time limit, `v0113k` three times (515 s on one emulated tablet, 1002 s on the next). While `v0113s` is on a tablet's list, Android's freezer of cached apps is off.
- **A-W11** (`cs_hands.cpp`, limit 11 min, a Lenovo Idea Tab Pro's screen): the sheet with two of its words typed, **Test the Words...** with all six, **Devices...**, a sheet that takes the place of another one, **Change Over...**; with a finger on the
  tablet held wide, with a pen on the tablet held upright and in German. The on-screen keyboard is open while the words are typed, a few letters are tapped on the keyboard itself (`keyFor`, known for the
  tablet held wide; once more when a finger that rested too long on a busy tablet gave a letter with an accent or, in the first row, its digit), and the whole window has to stand above it (`MobileRoom.cpp`; `v0109c` has the same with a stand-in keyboard). At the end a backup is chosen out of the tablet's Download folder (**Another Backup File...**), by hand in the file window, and restored.
  Then the same project is taken from the device (`pk::forget`, `KeyRing::removeKey`), and **Decrypt a Project...** in the guide under Help makes a readable copy of its backup: the backup and the place by hand in the file windows, the six words, the button above the
  keyboard, **Open the Copy**.
- **A-K02** (`cs_process.cpp`): the program starts with an unfinished "... (decrypted).part" of an earlier end and takes it away, and nothing else; then the script kills the app (`kill -9`) while it decrypts, and the app's next start (`--verify`) finds
  the readable files and the note, and takes both away.
- Seen on Windows in the complete suites (2026-12-29), never in a part alone: every part of `v0113c` and `v0113s` needs its own backup folder and its own USB stick (`useBackups`, `writersKeys`), because the parts run in one process. `v0113s`, part `meanwhile`: another device opens its copy again and again while the project is changed over. Part `restarted`: after the change-over the devices start again, with nobody to unlock the old key.

## v0112g (0.112.0: the guide for the NAS server and encryption)

- `qb_v0112g_tests` (xvfb; a few seconds): both texts have the same chapters, every button of the program that they name is in the program in that
  language, the compose text and the ports are those of `nas-server/`, no foreign placeholder is left; then the window in each language, in a
  process of its own: Help opens it, every link of its contents leads somewhere, the buttons copy and save the compose text and the sketch.
- The welcome project's new pages and links: `v040`.

## ls9, part `switch` (0.112.0: the encryption of a shared project)

- Two devices, a window on each: encrypting is refused while the project is shared, also by the switch in the options; after Leave or Stop Sharing it works.
  Without the fix: 6 failures. What happened without it (a trial of 2026-12-28, not kept): on the hosting device the files were encrypted, the service said that
  it hosted as before, and a text written after that was in no copy, though saving reported no error. On the joined device the host's next change went
  into the folder unencrypted, and the project file could not be opened any more ("damaged or was changed after it was encrypted").
- Changing between Markdown and RTF while the project is shared worked in the same trial, on both sides (one small project, both devices connected).

## v0112b (0.112.0: faster backups)

- `qb_v0112b_tests` (xvfb; about 25 s), parts with `QB_V0112B_PART=content|aside|memory|cancel|unread|full|restore`. `content`: the ZIP file is byte for byte the one of files
  packed one after the other (written with `addFile`), and a file that grows meanwhile. `aside`: how often a file is opened (inotify), and 41 files whose reading waits 50 ms each. `memory`: the highest
  memory use with a slow drive (`VmHWM`). `full`: a device without room, and a file size limit of the system (`RLIMIT_FSIZE`), which works without root. `restore`: every file compared, both project formats, an
  encrypted project (skipped without the encryption library).
- With the `Zip.cpp` of before (and only the read switch in it), 11 of its checks fail (2026-12-28).

## qb_tests, Word files (0.112.0; Linux 06632f91: what Word calls unreadable)

- LibreOffice opens files that Word refuses, so "soffice reads it" says nothing about Word. `wordProblems()` in `tests/compile_checks.cpp` looks for
  what Word stops at: undeclared prefixes, placeholders left in a value, numbers that are none, an `r:id` without its relationship *in the same
  part*, lists, styles, notes and comments that are not there, a comment's number used twice. A new part or element of `DocxWriter.cpp`
  belongs into a manuscript that these checks read.
- The cause of 2026-12-28: `"... w:lvlText w:val=\"%%3.\" ... w:left=\"%4\""` filled in with one `.arg()` after the other. A value that has a "%1" in
  it is filled in by the next `.arg()`. Texts of the writer and values with a percent sign go in with one `.arg(a, b, c)`.
- Not run here: Word itself. The files were also checked once by hand against the published schema of the format (ISO/IEC 29500), which is not in the
  repository.
- Without the fix: 8 failures.

## m6, page view: the letters on the paper (Android 0.112.0)

- The check lays the same text out once more as a PC does (12 points = 16 pixels) and compares the size of the letters, the lines of the first sheet and the number of pages.
  Its line "letters of ... points have ... pixels" says what was seen; before the change it failed on the emulated tablet. On a PC it can only pass.
- Two more: the letters have their former size without page view, and in focus mode the size of its own zoom.

## v0112r (0.112.0: small repairs without a suite of their own)

- `qb_v0112r_tests` (a few seconds): the name of an encrypted project among the recent projects (`Project::nameOf`, `AppSettings::addRecent`), and a picture in a PDF with
  more than one line of spacing, measured with Qt PDF (Linux's form asks `pdftotext -bbox`; Qt PDF gives whole points, so the text is 30 points large).
- **Pixels to an inch** (Android 0.112.0): what a QTextDocument scales to its paint device itself (pictures, fixed line heights, tab stops, the lines and spaces of tables) is in
  pixels of the primary screen, and Qt's plugin for Android gives that 72 to an inch, not 96. `screenDpi()` in `core/PageSetup.cpp` asks; three checks of this suite
  (picture, line height, tab stop) fail without it. On a PC the same can be tried with `QT_QPA_PLATFORM=offscreen:configfile=<file>` and a screen of `"logicalBaseDpi": 72`.

## v0112h (0.112.0: page numbers, headers and footers of Compile)

- `qb_v0112h_tests` (xvfb; about 15 s on a PC): the footers of every page of compiled files: a title page, a dedication and the contents not counted,
  numbered i, ii, iii, or counted; facing pages; pages before the text that are kept in the draft; formats of 0.111.0. The margins: the distance of header
  and footer for every margin and size. Mirrored texts by their place on the page. The Page page of the format editor in both languages.
- Qt PDF reads the PDFs (Linux's form asks `pdftotext -bbox`, which a tablet does not have). Every question for a place reads the page anew, so a
  line is measured once and only the words of short lines one by one; word by word the suite took 3 minutes on a PC.
- The Word files are laid out where `soffice` is installed; a tablet checks the parts of the .docx alone (64 checks of 74). Word itself has not laid out any
  of them.
- With the writers of 0.111.0: 34 failures (counted on Linux).

## v0112p (0.112.0: the three papers of a project)

- `qb_v0112p_tests` (xvfb; about 25 s): that none of the three papers follows another one, the project file and settings files, projects of 0.111 and of the test versions
  of 0.112, the window for new projects, File > Paper Size and Margins, the paper in the options (Main Editor), the print settings, and the compile window; the
  size of the paper is read from the Word file and the PDF. The windows once more in German, where no text may be cut off (`fits`, `listFits`, useful for other windows as well).
- **A-W10** (`cs_hands.cpp`, about 4 min, a Lenovo Idea Tab Pro's screen; Android 0.112.0): the same windows and the format editor's Page page by hand, with a finger on the tablet held
  wide, with a pen on the tablet held upright and in German (two translators installed for that round alone). File > Paper Size and Margins is looked at
  with three different papers, one of them the compile format's. A window that a tap opens with `exec()` holds that tap (`Hand::tap` waits below it): only the program may close it.

## v0112n and A-L02: encrypted projects on a server, on a tablet (Android 0.112.0)

- `v0112n` on a tablet has the parts `base`, `apart`, `apart0`, `reseal`, `home`, `found`, and `windows` (Linux's suite has the real server as well). `home`: the interfaces of the tablet and what counts as the home
  network. `windows`: also that nothing asks while the app is not in front (`QWindowSystemInterface::handleApplicationStateChanged`); without the change in `LiveSyncUi` one check fails.
- **A-L02** (`cs_livesync.cpp`, about 3 min): a stand-in for the server asks "Tablet" (the fifth second process, which Android really puts away) at its own address in the network. At home it
  gives its share by itself; an Emergency Opening that is asked for with the screen off is asked at the return, once; a window that is open stays through a screen off; Don't Allow. Then an
  interface like that of a VPN (the script's step "vpn on").
- **A-W09** answers the two questions of a server with a finger (wide) and a pen (upright), too.

## A-L01 and A-W09: Live Sync on a tablet that Android really puts away; the new windows by hand (Android 0.111.0)

- **A-L01** (`cs_livesync.cpp`, about 6 min): "Tablet" runs in the fifth second process (`ChildActivity5`, `QB_CHILD_PAUSES=1`: without
  `android.app.background_running`, so Android and Qt stop it as they stop the app), "Desk" in an ordinary one. Words typed, the screen off a moment
  later and the app ended there; 45 s with the screen off while the other device writes; another app in front with the connection gone; the
  host put away and back. Every word has to be in both copies at the end, and nothing may have become a question that is none.
  `focusEditor` brings its program in front, so Android puts the tablet's away: ask the tablet for its task first, and let Desk bring it back
  (`front` with `task`). The runs of 2026-12-26 waited in vain for a tablet that was behind Desk, screen on.
  The words typed last are on the drive, but not always in the document's `text.md`: a replica's files hold the host's newest text, and what the host has
  not confirmed waits in `livesync-local/`. The case looks in both (run 51986972095: the file ended 18 letters earlier, nothing was lost).
- **A-W09** (`cs_hands.cpp`, about 4 min, a Lenovo Idea Tab Pro's screen): the bar "... was changed on two devices", the window Compare opens, an answer in
  each, the Live Sync button's menu, the Fonts window, Put on the Server: with a finger on the tablet held wide, with a pen on the tablet
  held upright. Everything has to be in sight and in full (`notWhole`), as Android has it, too. The questions are planted in the project's
  folder. Pictures of the screen: `st-shots/A-W09-*.png`.
- The suites `lsr` and `v0111n` stay with Linux: they need its C library and the server's program.
- A suite that stands still on a tablet leaves `<suite>-stacks.txt`: the places of the program's own threads first, Java's after them, looked at
  twice, 3 s apart. One that ends without a result leaves Android's crash log (`logcat -b crash`) in `<suite>-logcat.txt`.
- What the suites of Linux took for granted and a tablet does not have: hard links (`ls8`: the backup's view is copied and can hold the last
  commit), a work folder below the test's folder (`v0111b`), a pairing that is over the moment the next one starts (`v1101l`).

## v0111i (0.111.0: the models of add-ons in "All AI Models")

- `qb_v0111i_tests` (xvfb; about 5 s): the window and the line above **All Models...** with the Translation Helper's own sources as the tool. Parts, each
  a process of its own: `real`, `german` (the four models of the real catalog and not the dictionary, their figures, the state, Remove, the
  helper's page following, cut texts, both languages), `work` (a small list from a server on this computer: Download, progress, Cancel, going
  on, the license question, a download begun on the helper's page, a wrong file), `old`, `old-german` (a helper without the interface),
  `off` (none, and one switched off).
- `QB_V0111I_OLD_HELPER=<libqb-translation-proofreading.so of 2.1>` runs the part `old` with that plug-in instead of the stand-in.
- Without the fix (the window and the count with the program's catalog only): 29 failures.
## v0111b (0.111.0: backups)

- `qb_v0111b_tests` (xvfb; about 75 s, most of it waiting for seconds and intervals): the names with a device's code, and that 0.110.0's form does
  not know them; the code file (damaged, six at once); `namesToDelete` with 120 names, its ends, and 400 lists by chance against the rule
  before; a real folder with two devices, other projects, sync copies and names without a code; what waits; two backups in one second,
  one inside the other; nearly full drives by a stand-in (`setSpaceProbe`) for one drive, two drives, a stick, Back Up To..., and
  how often the writer is told; the host by itself with an interval of 0.4 s (no change, change, restart, 0.110.0's state, failure, full drive,
  moved here, no hard links with changes while it copies); two services with a hand-over; the window, both tooltips, German.
## v0111f (0.111.0: the fonts of a project)

- `qb_v0111f_tests` (xvfb; about 20 s), one part alone with `QB_V0111F_PART=file|use|keep|box|open|sync|protocol|crypt`. The fonts are made in the
  test from the ones in `tests/fonts` and the system's typewriter font: the same letters under names no system has ("Harbor Test ...").
- `file`: the reader takes real fonts and reads 6,000 damaged ones without a crash. `use`: which fonts a project names, in Markdown and RTF. `keep`: a
  text, notes, styles, a mind map, and every window with a font list keep a missing font. `box`: `FontBox`. `open`: a project that brings
  fonts. `sync`: two services, a window, a client: the question, Send, Do Not Send, a font that arrives while its text is open, unsound files,
  a reader, Remove, Allow Again, a copy from before. `protocol`: a peer without the capability. `crypt`: sealed fonts.
- Not checked here: fonts other than sfnt by their real files, Windows, Android.
## v0111r, v0111q (0.111.0: writing without a connection, and the questions)

- `qb_v0111r_tests` (no display; about 20 s): the calculation alone, without a drive or a connection. `versions`: the counters and a copy that was set
  back. `parts`: both changes in one element. `cases`: each case by name (new, moved, deleted, trashed, renamed on one side or both). `many`: random
  changes on two to four devices that meet in any order; nothing written is lost and all end with the same project. `--seed 17` tells one run.
- `qb_v0111q_tests` (xvfb; about 60 s, `QB_V0111Q_PART=alone|devices`): what the writer sees. `alone`: a project with one question of each kind, the
  words, the window, each answer. `devices`: two services; the one with the window is away, both write, they meet, the bars and marks, the answers of
  both devices, "Not connected", "Everything sent", "Last active device". Look at the pictures `question-*.png`.
- What a device does while it is alone and at the meeting, with crashes and full drives in between, is in `lsr`; with real programs in the system test's
  cases S-F04, S-F08 and S-F16.

## v1101l (0.111.0: the repairs of Live Sync, each part alone)

- `qb_v1101l_tests` (xvfb; about 90 s): what the random test `lsr` does not reach. Without a connection: both changes of one entry in one
  (`mergeParts`), a refused deletion taken back (`withoutRemovals`), the order after `Outbox::split`, the highest commit number and the lock file outside the
  project folder (`Registry`), drafts of every kind (`makeSplitDrafts`), the base -1. With two devices and the program's window: a window that
  came before the copy was whole, an open mind map that another device changes, a document put into the Trash while another device writes in it,
  the Recovery Drafts window for a mind map, snapshots and a text whose document is gone, and a drive that takes nothing (a file stands where
  the folder of the waiting changes was, so that it holds for root, too).
  With two or three devices over TLS: the host's folder set back while a device was away, and the host writes and starts again (`setback`) or
  hands the hosting over (`setback2`); a copy left and joined again (`again`); a project used on another day
  (`newday`); 2,500 documents in one save, their folder deleted for good, the Trash emptied, and the copy is never made again for it (`much`); a window alone with a service that the
  test plays: what it makes of a change that is set aside, and of a copy that was made again (`played`); the sharing ends with unsent changes and a
  full drive, the computer is switched off, the project is closed twice (`ends`); documents that a window asks for in the seconds after the
  connection broke, and one after the other while the device comes home: every request gets its answer (`way`); a document that was
  handed over and is asked for again at once (`handed`).
- `QB_V1101L_PART=parts|early|window|drafts|drive|setback|setback2|again|newday|much|played|handed|way|ends|waiting` does one part.

## v1100z (0.110.0: the zoom of the inspector)

- `qb_v1100z_tests` (xvfb; about 15 s): the real main window with the Translation Helper's panel in its inspector (the add-on's sources, a stand-in
  for its host). Every tab at 50 %, 150 % and back at 100 %: each text has the zoom's size, each drop-down list and each button with text changes
  its least height with it. A new part of an inspector tab is checked by itself. Also the buttons of Objects made anew under a zoom, the
  strip of the writer's own server in a light and a dark theme, the helper's own window, a system font given in pixels (Android).
- Without the fixes of 2026-12-24: 16 failures.

## v1100t (0.110.0: the writer's own translation server)

- `qb_v1100t_tests`: server and device in one process over real TLS on 127.0.0.1, with a stand-in for the model: letting a device
  in (yes, no, taken back, a second one meanwhile, too many), a device that is known (forgotten here, removed there, at another address), a
  server with several addresses of which some stay silent, no way to the server at all, a connection that goes dead without a word,
  strangers and addresses from outside, questions in turns, Stop, a server that goes away and comes back, one with
  another address or with an address that does not work, Quillbinder's window (in English and German; a check looks for cut texts in every
  picture) and `ToolHost` 1.7. SKIP lines: no multicast on the loopback interface.
- The server's core is in `tests/translation-server`, copied unchanged from the Linux line (its README); the suite is Linux' without the checks of
  the server's own window, firewall, key and release files. Copy both again after a change there.
- The helper's side: `theWritersOwnServerTranslates` in the add-on's `tests/helper_tests.cpp`.

## v1100a (0.110.0: long texts and large Combined Texts)

- `qb_v1100a_tests` counts, it measures no time. A real `QSyntaxHighlighter` that sets `SpellHighlighter::formatsOf` stands beside ours:
  the same formats in every paragraph after each of 600 random edits (typing, deleting over paragraphs, sizes, links, bold, undo,
  redo), at another zoom, and while a word is composed (`QInputMethodEvent`) at seven places. A third text without any highlighter
  gets the same edits: the same reports (`contentsChange`), the same HTML at the end. A pass changes no text, no undo step, no
  "modified" and tells nobody; the next key is reported as one letter; a pass in the middle of an edit block waits.
- One layout for a pass over 700 paragraphs, none when nothing changes (the layout's `update` signal, sent once for each). In the
  program: 1,500 paragraphs opened and zoomed with fewer than 40 layouts, a Combined Text of 151 documents with fewer than 12 moves
  for each, then every document's place, height, title and text, and typing in the middle. Pictures `combined`, `combined-typed`.

## translator (the Translation Helper's Hy-MT3 7B, add-on 2.1)

- `qb_translator_tests` compiles the add-on's own sources (all but the CTranslate2 engine) with the add-on's `FakeHost.h` and
  `LockingEngine.h`, and uses `<build>/tests/fake-ai-engine` as the AI engine: the catalog, what the model is asked, `LanguageEngine`
  (stop in the middle of an answer, other words, unloading, a missing or older engine), `EngineChoice` (one model in the memory), the
  lines around a line and the text around a passage of the editor, which model is the standard one, the update from 2.0, the panel
  with the box Context, the options page (shots `translator-hy-mt3`, `translator-options`), the German texts, the two copied interface headers.
- With `QB_TRANSLATOR_REAL_LIB=<build>/qbai/libqbai.so.1` and `QB_TRANSLATOR_REAL_MODEL=<Hy-MT3-7B-Q4_K_M.gguf>`, or the small file, also the real model
  (about 6 GB of memory, a minute): eight texts whose meaning may not turn around, four of them only right with their context.
- The add-on's own checks (`addons/translation-proofreading/source`, `ctest`) are not part of the runs on GitHub; run
  `tp_helper_tests` by hand after a change there. Six of them still expected eleven languages until this change.
- The fake libqbai has `answer` (version 4): `QBAI_FAKE_ANSWERS`, `QBAI_FAKE_ANSWER_MS`, `qbai_fake_last_answer`.

## A complete test only when the software changed (2026-12-23, the user's rule)

- **The rule**: when a test case turns out wrong while the software is unchanged, the test case is corrected, that test runs again
  alone, and the work goes on where it was. The whole sequence does not start again for it, nor for a test that failed once and
  passes alone. A complete run is for changed software. (Until then the release compared the whole source with the tested commit,
  so that one changed line of a test asked for every test and a new APK.) A failure is first looked into: a test is corrected
  when the test was wrong, never to get past a fault of the program.
- **What to do**: correct the test (or add one), push it, and start `android-system-test.yml` on the branch for its kind (`suites`
  or `system`) with the input `cases` left as it is ("open"). Its first job (`plan`) finds out what is open and runs only that;
  nothing is built or started when nothing is open. A complete run that is still going goes on beside it; only a new complete
  run (the software changed, or "all") ends the older ones of its kind. Names in `cases` run just those. The commit statuses
  `android/suites` and `android/system-test` are green when nothing of the kind is open, and pending while something is, or while
  the complete run is still going (started once more after its end, the workflow finds nothing to run and makes it green).
- **How it is decided** (`tools/release-gate.py`, one file for the three systems): the newest complete run of *the same software*
  counts, that is, every file that differs is on the list `tests/test-only-files.txt` of both commits. Open are then the tests
  that failed in it (or that no tablet came to), and the tests whose own text changed since: a suite's file by
  `tests/CMakeLists.txt`, a case by its function in `tests/crashsafe/`, its line in `cs_list.cpp` or a helper that no other case uses,
  and the suites that the list names for a file (the README, a workflow). Each has to pass in a later run, with the test as it is
  now. Test files of several tests are only named, for the next complete run: when a hand of the A-T, A-P and A-X cases
  (`cs_hands.cpp`) was wrong, name the cases it concerns in `cases`. `python3 -I tools/release-gate.py --kind system --full FULL
  --reruns RERUNS --need profile=full --need apis=36 --plan` says it for the commit that is checked out.
- **The list** holds the tests, the workflows and scripts that run them, and the notes. Everything else is the software: the
  sources, the help and its pictures, the APK, the scripts that build it and its libraries, `android.yml`. A file is not put on
  it to save a run; a file added together with its change does not count, because the tested commit's list counts, too.
- **The records**: each run ends with one line on `ci/android-suites` or `ci/android-st` (`tools/ci-branch.sh record`): a complete
  run in `FULL` (the last 10), a run of some tests in `RERUNS` (the last 60). `packaging/android/android-test-join.py` puts the
  tablets' summaries together; a tablet that was lost leaves only its own suites or cases open, by the run's `list=` line.
- **The release** (`release-android.yml`) reads these records, and takes the APK of the last fast build as long as the software is
  the same: a corrected test asks for no new APK.
- The suite `relgate` (`tests/release_gate_tests.py`, Python only, no build; run it by hand) checks all of it on a small history of its
  own, and that a suite that reads a file of the list is on that file's line.

## A-T01 to A-X24, A-F02, A-W02 to A-W08: a hand on the tablet (Android 0.109.2)

- `tests/crashsafe/cs_hands.cpp` goes through every menu of the menu bar, the right-click menus and the windows they open, and uses
  every button, box, list, field and slider in them: `A-T..` a finger, `A-P..` a pen, `A-X..` a mouse, 24 parts each. `Hand` aims
  beside the middle, trembles, rolls as it lifts, taps for 45 to 330 ms, slides through a menu and lifts on an entry, scrolls,
  taps twice, changes its mind. The events come from Android's own input (`TestInput.java`: `tap`, `stroke`), not from Qt.
- The same hand again: `QB_CS_SEED` (the seed stands in the case's log); one entry or window alone: `QB_CS_ONLY`, a pattern on
  "Menu > Submenu > Entry" (in A-F02: finger, pen or mouse).
- A fault says the hand's way and what the program was given meanwhile (presses, releases, windows shown and hidden, each with its
  widget and place); the first three faults of a part have Android's picture of the screen. Each window is compared once with
  that picture: a window drawn elsewhere than the program thinks takes its taps beside its buttons (rc4's fault with the
  windows Qt for Android opens maximized).
- What does not answer is a failure; what answers but is smaller than 4 mm is listed with its size, not judged.
- An emulator does not show: how far away a pen is felt, a palm on the glass, a digitizer's faults at the edges, a wet finger.
- Each part first makes, by hand, what a walk meets only now and then: a list's first line, a list that opens (`firstLineRound()`), open menus in the
  wrong order (`menuOrderRound()`), a finger that rolls over a button's edge (`buttonEdgeRound()`), a pen that passes over a menu.
- A window that shows progress is not waited for from the timer that found it: that timer runs inside the work it shows (A-T24 of run 51227316457).
- A-W04 compares the menu bar and the first toolbar as the program draws them with Android's picture of the screen.
- A-W06 types Enter on Android's own on-screen keyboard and notes how it comes (a key, or a text of one line break). A-W07 taps into a bold word, taps
  on one with a comment (the comment gets the keyboard), then brings the cursor into it, waits each time until the keyboard marks the word, writes, undoes, deletes (also with a held Backspace) and saves meanwhile; then another device's words come in
  (0.113.0) while the keyboard marks a word, in the middle of a word, and while the letters wait for the document; the window must
  not have moved then (`windowUp()`), nor when a finger comes back from the notes in the
  lower half of the screen, for which it must have gone up; then it writes with
  a script's list and the quick search's list open, and looks whether the line at the cursor stands above the keyboard; at the end a finger comes from the notes into the binder while the window is up. Both know the
  places of the keys on the emulator's keyboard (`onKeyboard()`, `keyFor()`); a key that is not found fails the case: look at its picture after a
  new system image. A digit in the place of a letter of the first row is a key held too long by a busy emulator and counts as that letter in A-W07. (A-W06 first took the keyboard's pixels for units, tapped beside the screen, and passed without having typed anything.)
- A-W08 opens the Fonts window of a style for a minute and asks Android each time whether its view can be seen and tapped (`TestWindow.stateOf()`); then
  it takes a window off the screen on purpose (`spoil()`: hidden, behind, without its size) and looks whether the program brings it back
  (`MobileShown.cpp`), shows it again (the picture of the screen) and gives it taps. New menus and windows are told nothing (`hold()`, `lose()`, `letGo()`: Android's
  thread stands still while Qt makes the view, and what Qt posted to it is taken out), which is how it really comes about; and a submenu that opens as the program looks at its
  menu keeps its place before it. Android's Back closes such a window, any other and a menu, and the app stays on the screen. A window that A-T, A-P or A-X does not find on the screen says in its fault what Android had it as.
- The check after a case read the case's steps from outside again (until 2026-12-23): it pressed Back, and its pictures took the place of the case's
  own. A-W08's showed the home screen; nothing in the program had put the app away. The script now takes the steps away before the check.
- Needs: `O` steps from outside, `W` 2560 x 1600 at 2 pixels a unit, `D` 2944 x 1840 at 2 pixels a unit (Lenovo Idea Tab Pro 12.7).

## v1000a (Android 0.109.2: Enter keeps the format)

- `qb_v1000a_tests`: key presses in the real window, in a Markdown and in an RTF project: two Enters after a "No Style" paragraph
  (two lines, the same spacing after them, also saved and opened again); a font, a size and an alignment set by hand; one undo step
  per Enter; Enter over a selection whose cursor is on an empty line, selected down and up (text with bold, a comment, a linked
  footnote and a Block Quote is replaced, one Undo brings all of it back); Block Quote, Heading 1 and lists over empty lines; a
  selection in a list; a page break before the paragraph; a read-only text; Combined Text. Then an object's long text field
  (`ObjectTextEdit`) and a mind map note (`NoteTextItem`), whose lists and headings stay with Qt. On 0.109.3, 35 checks fail.
- On Android a third round hands every Enter in as an on-screen keyboard does (a `QInputMethodEvent` with a line break); without
  `MobileWords.cpp` five of its checks fail.

## v0109c (Android 0.109.2: the words of the on-screen keyboard)

- `qb_v0109c_tests`: `Keyboard` stands in for the keyboard and for Qt's part for Android (the same events in the same order as Qt's
  `qandroidinputcontext.cpp`, read in 6.11.2; check it against a new Qt). In a Markdown and an RTF project: a bold word, a comment
  and a footnote marked and handed back; a save meanwhile; letters into such words; a new word, corrected words, curly marks, dashes, emojis,
  deleting, a selection, a long text; Undo while a word is marked; the lock of a shared document; a read-only text. Then 200 random rounds each in
  a `QTextEdit`, a `QPlainTextEdit`, a mind map note and a `QLineEdit` against a plain string (a second argument sets the rounds; 5,000 were
  run once). Without `MobileWords.cpp` 28 checks fail. The line at the cursor above the keyboard, with a stand-in for the keyboard's place
  (`mobile::setKeyboardTopForTest()`): 7 checks fail without `MobileRoom.cpp`.
- (Android 0.114.0) Before them, eight times: a new window, and a menu right after it. It has to stay, and its submenu has to open. `MenuWatch` writes down what happens meanwhile (windows shown and hidden, the keys, the program's state) and, when the menu is hidden, by which functions.
- (Android 0.113.0) At the end the menus: a menu taller than the screen (so that the pen's press waits, as in Change Icon) with submenus. The pointer leaves the entry 890, 930, 970, 1010, and 1050 ms after its tap, beside the menus or over the
  next entry, and comes into the submenu 60 ms later: the submenu is there, and the tap reaches its entry. Without `kMenuAway` 7 of 16 checks fail. The moves come as a mouse's, as Android tells a pen above the glass, and only the presses as a pen's;
  a round in which a busy tablet was away for more than 500 ms is done again. In the system test the pen waits beside three open menus (`passOverRound`).

## v1000b (Android 0.109.2: the personal dictionary, names that look alike)

- `qb_v1000b_tests`, from Linux's suite of the same name without its second processes (the app has one window): the list changed in
  its file meanwhile (a word added, one removed) and then a word added here; the Personal Word List dialog; a write that fails
  (`QB_TEST_WRITE_FAILS`) and is made up for when the app is left; the file removed; the apostrophes, the umlaut stored in two
  ways and capitals, with en_US and with a small ISO 8859-1 dictionary (`de_QB`) of the suite's own; the right-click menu.
- The suite copies the app's dictionaries out of the APK itself (`mobile::copyDictionaries`): only the program's own start does that, and
  without it nothing is marked (the suite's first run on a tablet, 51250725050: 8 checks).
- The runner (`android-tests.sh`) switches Android's own messages off (`hide_error_dialogs`), as the system test does: `v019` makes its
  program crash twice, and in one run of five Android then refused the suite the clipboard ("application is not in focus"). That a crash
  message lay over it is likely, not proven; a failed suite's log now names the window that has the tablet's focus.

## v0109b (Linux 0.109.2: the combined quick search, the daily writing history, Import and Split)

- `qb_v0109b_tests`: `search::quickPattern` and `countMatches` (one phrase, any case, inside longer words, the count's limit);
  a project with a title finding ("The Old House"), a synopsis finding ("old housekeeper"), a text with three matches (Dusk),
  one with "the house was old" (not listed) and one with one match (Sea): the list in its order; no arrows while the field is
  empty, both shown with the list, inside the field in the order X, previous, next (Qt keeps the X leftmost); the list as tall
  as its seven rows (the headings get the height of a finding); Down and Up keep the typed text in the
  field; a click on Dusk (mouse on the completer's viewport) opens it at its first match with three marks; the arrows are
  pressed as buttons (`QToolButton` whose `defaultAction` is `quickSearchPrev`/`quickSearchNext`): match by match, on to Sea,
  around to "The Old House" (status note "first match"), Keeper, Dusk; back the same way, into Dusk at its last match; typing
  more keeps the old list and the marks (checked at once, before the 0.2 s), then the new list; one document with one match
  hides the arrows, with two shows them, one letter empties the list; the X empties field and list and removes marks and
  arrows. The writing history: the first change of a day (baseline of yesterday) counts; a second computer (no baseline,
  today's 5 words saved) goes on to 6. Import and Split: "***" at the end with empty lines after it gives two documents, also
  with two empty lines as the separator; a last part with text and empty lines stays.
- `qb_v0106b_tests` (259): the first Down now leaves "the" in the field (it showed the hit's title before 0.109.2).

## v0109a, storyarc and v0100c (Linux 0.109.1, items 363, 408, 409)

- `qb_v0109a_tests`: the quick search (363): all findings listed (15, not ten of each kind); a finding clicked with the mouse on
  the completer's list (press and release on its viewport, as the writer does it: the press writes the row's title into the
  field, which rc10 then searched for) opens the document with the word marked, selected and in view, the field keeps the typed
  text and the list folds up; a click into the field drops the findings down again, current with the project; the list follows
  the field's text; the X (`_q_qlineeditclearaction`) empties the field and the list. Read Aloud's volume (408): `applyVolume`
  and `limit` on synthetic tones (100 % unchanged, 50 %, 0 %, 200 % of a quiet and of a loud piece, a loud burst, the 10 ms going
  over), `resumeAt`, the setting's range and `readsLike`; the toolbar's volume button, its slider, the value kept on folding up
  and read back by `Settings::load`, the slider following a value set elsewhere.
- `qb_storyarc_tests`, its part "409": a Draft of 150 documents in three folders: the whole Draft in view on opening, the
  numbers thinned out, the slider's right end and left end, the wheel around the mouse (sent as a `QWheelEvent`), a drag and a
  click (sent as `QMouseEvent`s with their global places: the graph moves under the mouse), a narrower window, opened again.
- `qb_v0100c_tests`, its part "0.109.1 (item 408)": a reading with the fake libqbai at real speed whose volume changes while it
  reads (louder at once, the peaks held), while paused (quieter, still paused) and to 0; the fake output's
  `qbai_fake_out_level` gives the peak and the RMS of what was written since the last stop.

## v0106w; W-D01, W-U01, W-O01 to W-O03 and the Windows forms of every case (Windows 0.106.0, items 299 to 313)

- `qb_v0106w_tests`: the built-in themes and compile formats in German (311): the theme list and a loaded theme show the German
  names, the ids and the formats' stored names stay English, Shelin's Dark Theme keeps its name, a format of the writer's own keeps
  its name, the compile window lists the German names and Save keeps the English one in the project. On Windows also: the text font
  beside the program (`<program>/fonts`, Noto Serif) is loaded by `fontinstall::reload` and is the automatic font (300); which keys
  type a character with Ctrl+Alt (`winkeys::typedWithCtrlAlt`: German 7, 8, 9, 0 and Q; no letter of the program's commands; no US
  key) (310); the writing tools' link folder (`toolhost::Host::linkDirSafe`): a folder open to everyone is closed, a junction and a
  missing folder are refused, the program's own folder passes (312). SKIP lines for the Windows parts on Linux.
- System test (Windows; `cs_win0106.cpp`, `cs_livesync.cpp`): W-D01 the dark theme in the real program (the driver's op `look`:
  style Fusion, dark menu bar and toolbar, Noto Serif as the editor's font); W-U01 Help > Uninstall removes the program folder after
  the program has ended and keeps a project in it; W-O01 to W-O03 Windows' own Open, Save and folder windows through UI Automation.
  S-C05 and U-05 print through Windows' own print window ("Microsoft Print to PDF"). The Windows forms of the other cases:
  `docs/dev-notes/windows.md`, "Windows 0.106.0".

## v0106b, v0106c; S-Q01, S-F11 to S-F15, X-17, X-18 (0.106.2 rc8, items 221, 232, 259 to 281)

- `qb_v0106b_tests`: Down and Up in the quick search's list skip the headings (259), Place This Toolbar's line around the pane
  pointed at (261), the Co-Op color button with and without the device's id (262), the name plate (263), the window as it was left
  (265), the binder beside a toolbar: its list keeps its width (266, fails without the fix), no horizontal scroll bar at several
  heights, numbers and dates of the system's format in child processes (267, `QB_V0106B_LOCALE`), extra toolbar rows at 1920, 1280
  and 1024 px (268), a join's steps (270), the server check (280, `FakeLiveSyncControl`), every picture of the program drawn without
  a warning (found by S-Q01: the snapshot camera). `ls4`: the host's colors (264); `ls5`: Live Sync switched off with the hosted
  project open (274, found by S-F13, fails without the fix); `v0990n`: Read Aloud's Play and OK in Options (269, 271).
- `qb_v0106c_tests` (221, 275), with real models only (`tools/real-model-checks.sh`): every voice of every model reads a set of
  sentences in each of its languages, each with sound, at -21 LUFS within 2 LU. `v0105b` with `QB_HW_BRUSH` (276): BRUSH's writers
  (`tools/brush-lines.py fetch <json> [writers]`, downloaded by the test, research use only, never in the repository): rc8 on four
  writers, errors per character 0.151 -> 0.111, 0.202 -> 0.101, 0.262 -> 0.170, 0.358 -> 0.174, the trained rows used for all four.
- The system test, real programs through the driver: **S-Q01** the Quillbinder PIN's whole path (278; `QB_TEST_ASK_PLACE` lets the
  question come in a test build). **X-17** and **X-18** run only in KWin's virtual Wayland session (`tools/run-kwin-case.sh [ids]`,
  `QB_KWIN_WIDTH`, `QB_KWIN_HEIGHT`, `QB_KWIN_SCALE`; `QB_KWIN=<copy>` where a sandbox refuses KWin's file capability): the pointer
  and the keys go through KWin's fake input (`tests/crashsafe/wl_fake_input.cpp`, libwayland-client opened at run time;
  `KWIN_WAYLAND_NO_PERMISSION_CHECKS=1`); X-17 the toolbar drag, the line, Place This Toolbar, full screen and the Menus button (277),
  X-18 the window as left with Shelin's profile (265) and the binder beside a toolbar at two window sizes and after a restart (266; a
  3840 x 2160 screen showed the cause). **S-F11** (Co-Op, 272) and **S-F13** (Live Sync switched on with the hosted project open, the
  takeover and the reunion, 274) on two computers in one network: `tools/run-two-computers.sh agent` on one (port 47700),
  `tools/run-two-computers.sh cases <address:47700> S-F11 S-F13` on the other (Live Sync's port 50573 and mDNS between them).
  **S-F12** over the internet through the official server (272, 273): the host on a GitHub machine (a push to `wan-peer/<word>`,
  `.github/workflows/wan-peer.yml`), the guest on a VM of the writer's network (`QB_CS_ROLE=guest QB_CS_NONCE=<word>`); the code and
  the host's results on the pre-release `wan-peer`. **S-F14** Live Sync online at quillbinder.net while Read Aloud reads (232), with
  the real parts. A test build has no libqbwan: `tools/get-wan-lib.sh` takes it out of a released AppImage (`QB_GET_VOICE=1`: also the
  voice engine and Pocket TTS's English voice); `QB_WAN_LIB`, `QB_VOICE_ENGINE_LIB`, `QB_CS_POCKET_DIR`. `QB_CS_LIMIT_SEC` sets a case's
  time limit in `tools/run-crashsafe.sh` (a case that waits for another computer).
- The driver (`tests/crashsafe/driver.cpp`): where widgets stand in their window, the last mouse event, the main window's state
  (`window`), the open menus with their entries (`popups`), a menu entry by its text (`menuEntry`), a view's scroll bars, rectangle
  properties as `x,y,w,h`, the platform in `ping`.

- **S-F15** (232 with a released AppImage, as a writer has it): `QB_CS_APPIMAGE`, `QB_CS_ENGINE_PKGS` (the release's
  `voice-engine.qbpkg` and `ai-engine.qbpkg`, installed with the program's own `--install`) and `QB_CS_POCKET_DIR`; all three from
  `QB_GET_VOICE=1 tools/get-wan-lib.sh <tag>`. The AppImage is started from its file through its runtime (FUSE where the machine allows
  it, else `APPIMAGE_EXTRACT_AND_RUN`; `QB_CS_APPIMAGE_EXTRACT=1` forces that), First Start answered with OK (it moves the AppImage to
  `~/Applications`), Live Sync turned on in Options (without a key store the program asks: the Quillbinder PIN). The driver is
  preloaded into the release program (its Qt files are byte for byte the test machine's 6.12.1) and named by `QB_CS_DRIVER_NAME`,
  because the program's process is not always the one the case started; it does not start in `--install...` runs.
  Since 0.108.0 a release has only the full AppImage: `get-wan-lib.sh` takes it (the small one where an older release still has it)
  and the two engine packages from its `full-addons` folder when the release does not list them (372); the first start installs
  those add-ons before the program comes, so the case waits up to 10 min for it (time limit 20 min).
- **The artifact downloads of the test workflows** (`system-test.yml`, `windows-system-test.yml`, `android-system-test.yml`,
  `windows.yml`): 15 minutes at most, then once more (an `id`, `continue-on-error`, and a second step `if: steps.<id>.outcome !=
  'success'`). In rc8's proof one shard's download hung 87 minutes before any case; `stshard` checks every download has both.
## v0106a; U-32 to U-35 (0.106.0, items 253 to 258)

- `qb_v0106a_tests`: a watcher's live count (253), the column arithmetic and the pane sides (254), the welcome page and its picture in
  every language (255), Shelin's icon bar and Save as Standard Set (256, 257), and in a real window the pane bars (Place This Toolbar,
  the drag by the grip, a kept top after a new load, a shorter window, a hidden pane, another order, the upright shape, the turned
  boxes, Reset) and full screen (the menu bar, the Menus button, Escape, the start option, every shortcut an action of the window,
  with the small interface). From the run's own findings: a turned button grayed with its box and a box that keeps the enabled
  state the program set when it is turned and back; an unloaded document leaves no live count behind; a toolbar moved with a
  project open reads no setting anew (`AppSettings::changed` stays quiet; it fails without the fix in `profiles::computerId()`).
  Since issue #102: the upright Status toolbar paints the status of the document clicked in the binder, of one set in its list or
  elsewhere, and a renamed one, without the mouse over it (5 of its 7 checks fail without the fix).
  It links `translations.qrc`; with `QB_WELCOME_PICTURE=<file>` and `QB_LANGUAGE=<code>` it makes the welcome page's picture of that
  language and nothing else (`resources/welcome/README-pictures.md`).
- The system test: U-32 (toolbars at the panes' sides, by the mouse), U-33 (the turned boxes used), U-34 (the icon bar's standard set,
  Shelin's), U-35 (full screen without the menu bar); S-F09 also reads the watcher's count (the driver's `editor` answer has `count`).
  U-31 follows the side bars (the window's edges are no longer Qt's areas).

## v0105a, v0105b; the system test's failures and its proof (0.105.0, items 244 to 251)

`tests/v0105a_tests.cpp`: Co-Op's arithmetic (diff, apply, the checksum, the message, refusals), `DocumentStore::applyLive`, the
editor's marks, `CoOpWindow` against a fake service on a memory link pair (the stream, the release after 5 s with a last full copy,
the watcher's apply, its put-off reload), the annotation on the editor's paper (248), the toolbars at the side edges and the places
per computer (249). `tests/v0105b_tests.cpp`: the writer's words and mix-ups (251, step 1); the last layer read from an ONNX file
made in the test, the writer's rows and their file, the training on a made-up model whose "2" the writer writes like its "1"
(step 2); with QB_HW_MODELS (a folder with `ppocrv6-small.onnx` and its codec, `tools/real-model-checks.sh` fetches it) and the
ONNX Runtime pack: the copy with the features reads, a training on 160 drawn lines runs. `v0104a` has 244's check (the link
handler's registration removed by Uninstall).

The system test (`system-test.yml`) writes `failed=` and `all=` into its notes and its job ends red when a case failed or did not end
(`tools/system-test-join.sh` counts the planned cases of each shard); `release.yml` releases Linux only from a commit whose tree has
a `status=done profile=full all=yes failed=0` system test (`untested: true` to override, by the user's word only).
`tools/run-crashsafe.sh` writes each case's commit into its result line; `--older <commit>` lists the passed cases of an older commit
(the case-by-case method's proof). New cases: S-F09, S-F10 (Co-Op), S-H07 (251), U-31 (249).

## wan3: joining over the internet with a code, the QR code, the link handler, the icons (1.0, card N4, item 164)

`tests/wan3_tests.cpp`, on Linux, Windows and the Android suites' app (the runner starts the test relay for wan1 to wan3).
The join code and the link (written, read back, also wrapped and with an IPv6 server and a test relay's ports; refusals
with a sentence each); QR codes through ZXing-C++ (the link written and read back, turned, small, from a 2,400 x 1,800
camera frame); through the test relay with `wanOnly`: a device that never paired joins with the code, the host is asked
(`Service::joinAsked`: the device's name and the title), says yes as an editor; the copy equals the host's folder; both
are paired; the link runs over the host's endpoint; `Service::netJson` on both and W_NET to a window; an edit reaches the
host; then the refusals (the code a second time, a closed invitation, a changed secret, which the host is not asked
about, the host's no); the invitation window, the Join window's code field and the status icons with the fake control
(pictures `wan3-invite.png`, `wan3-invite-ask.png`, `wan3-join.png`, `wan3-qr.png`, `wan3-icons-*.png`, the icons
four times their size); the link handler of the system (Linux: `.desktop` and `mimeapps.list` in the suite's
XDG folders, other entries kept; Windows: a registry key of the suite's own through `QB_TEST_SHELL_CLASSES`; Android:
the activity alias on and off, and a VIEW intent to the app that reaches the Join window's code). About 30 s on Linux.

## wan2: Live Sync over the internet (1.0, card N3, item 164)

`tests/wan2_tests.cpp`, on Linux, Windows and the Android suites' app (the runner starts the test relay for wan1 and wan2,
`packaging/android/android-tests.sh`). In one process: the server code and the server field; the settings (WAN off at
installation and after a start unless kept on, the secret in the key store and in no settings file, the official choice
of 0.100 to 0.114 read as its address); WAN off (two services in the local network, libqbwan not loaded); two services through the test relay
(`Service::Config::wanOnly`: only `iroh:` addresses are dialed): the join over the internet, the link on the host's
endpoint, the host's endpoint id from its presence kept as `hostWan`, edits both ways, the relay stopped during the session,
the host's WAN off and on (the session joined again by itself); a device with `QBWAN_TEST_NO_DIRECT` (no data, the help
window's signal once); a wrong pin (`QBWAN_RELAY_PIN`); three devices over the internet (two clients that never paired link
directly; the host stopped: a new host is elected and the other joins it over the internet, about 45 s); the options page's
group and the help window (pictures `wan2-options.png`, `wan2-help.png`). About 75 s on Linux. lsx and wan2 dial only
`iroh:` addresses for their internet parts (`Service::setWanOnlyForTest`), since the local address would be taken first. lsx's fourth part is the same over the internet between two
processes (Linux) or the Linux conductor and the emulated tablet (`android-lsx.sh` starts the relay from the app's artifact;
the conductor reaches it at 127.0.0.1, `QB_LSX_RELAY_HOST`).

## syncserver and the job "server": the sync server's install script (1.0, card N1, item 165)

`tests/sync_server_tests.py` (suite `syncserver`, Python only, offline, Linux's full test): `tools/sync-server-archive.sh`
(exactly `install-relay.sh`, its README and `LICENSE` in a folder of the archive's name, the repository's bytes, the same
archive twice, a bad version refused); the script's settings as settled for 165 (by their text); no address but the
documentation's (192.0.2.0/24, 198.51.100.0/24, 203.0.113.0/24), no host name but GitHub's, rustup's and example.org, no
43-character token in the script or its README; the four log filter patterns (Python's `re` on the same patterns as
systemd's PCRE2: no construct where the two differ) on lines with and without an address; the download page's card; the
release workflows make the archive before the key is on the disk; linux.yml's job `server`.

The job `server` of `linux.yml` (every push to a work branch, part of the status `linux/full`) runs the script itself as
root, from the unpacked archive: on the Ubuntu 24.04 runner (the address found by the script) and in a Debian 13
container with systemd as process 1 (`--privileged --cgroupns=private`, the address given with `--address`).
`tests/server/relay-run.sh` installs the second newest relay 1.x (`QB_RELAY_VERSION`) and checks the service, its user,
sandbox and capability (CapEff 0x400), the ports with `ss`, ufw's rules, the files' rights, `/generate_204` on port 80,
the fingerprint against `openssl s_client`, the handshake, the log filter (a transient unit with the service's
`LogFilterPatterns=` lines), the update's dry run and the update, a second run, `--new-secret` and `--uninstall`.
**iroh-relay checks the secret only after the WebSocket upgrade** (inside its handshake, `serverside_inner` and
`authorize_with` in iroh-relay 1.6's `protos/handshake.rs`): a request with a wrong secret gets "101 Switching
Protocols" too, so `curl` cannot tell. `tests/server/relay_check.py` does what iroh's client does: TLS with the pin,
the upgrade (`Sec-WebSocket-Protocol: iroh-relay-v2`, `Authorization: Bearer`), the server's challenge (frame type 0, a
QUIC varint, then 16 bytes), the answer (type 1: the Ed25519 public key's 32 bytes, then postcard's length 64 and the
signature of `blake3::derive_key("iroh-relay handshake v1 challenge signature", challenge)`), then type 2 (allowed) or
3 (denied, a postcard string). It needs `cryptography` and `blake3` (pip, in a venv on the runner).

## sticky: Sticky Notes (1.0, card S1, item 170)

`qb_sticky_tests` (Linux's full test, Windows' suites, the Android suites' app; `xvfb-run -a ./qb_sticky_tests <shots>`): the part
compiled into the suite (`PluginManager::addToolForTests`). The interface 1.5 (the editor view, the header buttons, the menu
places, Ctrl+Alt+J, the commands off without a project); placing (Esc, a right-click, a click with the scope menu answered, the
marker at the edge); every scope and where it is kept; another document; a text note that follows a line written above it,
one whose line is rewritten, one whose text is gone (`lost`, at the top, a tool tip); typing and the color written; Show
Sticky Notes; a resting pointer, a click (a tap) and a click elsewhere; the list window; a change of scope moving the note
between the project and the settings; deleting; a write as the project closes; a moved project; a restored backup; the old
add-on's notes taken over once (and not again after a delete); an encrypted project (the note's file sealed, no plain text
in any file); a bad name refused; the plug-in file built (not on Android). Screenshots `sticky-light*.png`, `sticky-dark*.png`,
`sticky-light-list.png`. The program's own window has no window manager in the suite: it is made active again after a menu.

## Every push builds and tests the three systems (S0 of the 1.0 process, 2026-12-05)

A push to a work branch (`linux/...`, `win/...`, `android/...`, `all/...`) starts four workflows on GitHub's machines
(free for the public repository), and each sets one commit status for the pushed commit:

| Status | Workflow | What it means | Time (measured 2026-12-03 to 2026-12-05; S0's first run in brackets) |
|---|---|---|---|
| `linux/full` | `linux.yml` (new) | the build with the test switches and the full suite (`tools/run-all-tests.sh`, X11); a failed suite runs once more | about 55 to 60 min (60) |
| `windows/full` | `windows.yml` | `win-ci.sh`'s full run (`[build-only]` and `[suites: ...]` leave it pending) | about 45 to 70 min (70) |
| `android/build` | `android.yml` | the APK built and the start check on an emulated tablet (`[no-emu]` leaves it pending) | about 22 to 29 min (29) |
| `android/suites` | `android-system-test.yml` | the full test's suites (`android-tests.sh`) on six emulated tablets | about 15 to 28 min (28: a branch's first push builds the test app without a cache, 20 min) |

- A newer push to the same branch ends the older runs. Windows and Android keep one queue for all work branches (they
  share the pre-releases `win-ci`, `android-ci`, `android-st`), so a push to one work branch also ends another branch's
  run; work goes one job at a time anyway. **A push to a work branch ends a running Android system test** (an
  `android-st/` branch): the two share the pre-release `android-st`. An `android-st/` branch alone reads
  `packaging/android/system-test-run.txt`; a work branch always runs `kind: suites` on six tablets.
- main: every merge builds Linux (it fills the test build's compiler cache), Windows and Android once (P3), without
  suites: the branch's run checked the same tree before the merge.
- `linux.yml`'s steps up to the build are a copy of `release.yml`'s job `tests`: change both together (the suite `deps`
  compares them). Only its small job `status`, which checks nothing out, may write (the commit status).
- The checks: the suite `deps` (triggers, statuses, rights, the copy).

## lsx (1.0, card L: Live Sync between two machines)

- Two devices in two processes: pairing (the far device asks), this device hosts and the far one joins and edits, then the
  far one hosts and this one joins and edits; every check is the conductor's, the far device only obeys
  (`hello`, `pairWith`, `pairState`, `pairConfirm`, `make`, `share`, `access`, `join`, `state`, `hash`, `read`, `write`, `quit`).
- Linux's full test: the far device is a second process of the suite on 127.0.0.1. Android: not in the tablets' list; the job
  `lsx` of `android-system-test.yml` runs it between Linux and the tablet and counts in the status `android/suites`.
  Windows: not run (two Windows processes add nothing to ls5 and ls10; Windows to Linux cannot be reached on GitHub).
- v0920 (1.0): its update-file check makes a Linux release with Linux's line of `CMakeLists.txt` (the tool reads it); a
  Windows build carries its own number, so the check failed once the lines differed (Linux 0.100.1, Windows 0.100.0); its
  Windows part makes the Windows release with the build's own number (`versionW`), which the tool reads with `--system windows-x64`.
- v0211 (1.0): the zoom migration check removes every part's and tab's zoom key first, as a settings file of 0.21.0 has it;
  the tablet's start had written the preview's key, so the preview kept its own zoom (item 166).
- v0100p (1.0): the queue check waits for the last recording's text together with an idle queue; the queue is idle for a
  moment between two recordings, and on Windows the wait ended in such a gap now and then (item 152).

## The suites on Windows (Windows 0.100.0)

Windows 0.106.0 (item 301): the 22 suites Linux runs and Windows did not count were tried as explore suites; the first
round's passes count now (v0105a, v0105b, v0106a, v0106c, m6, m12, v021, v0211, v040, v0401, v050), the others count once
their Windows forms pass (what each needed: `docs/dev-notes/windows.md`, "The explore suites' second round").

Every suite of a function Windows has runs and counts on Windows (`packaging/windows/win-tests.sh`, `SUITES`; the list
of explore suites is empty). Not on Windows: the Python suites of the repository's files (secwatch, deps, verlines,
addonentry, stshard, models5, models6, models7, models8, v0100q: the same files on every system, checked by Linux's full test)
and v0100d (the key store's wait on the session bus). The Linux-only checks inside the suites have a Windows form under
`Q_OS_WIN` (the list is in `win-tests.sh`'s header); `tests/test_links.h` makes a link to a folder on both systems.
Races found on Windows and fixed for every system: ls1's HELLO with a wrong id (sent before the client had answered the
server's ID: BAD_FRAME instead of IDENTITY_MISMATCH, also seen on Linux machines) and its pins (awaited on both ends);
the pairing helpers of ls5 and ls9 end their connections with the call (a later pairing wrote into an earlier call's
variables). With `QB_LS_TRACE=1` (test builds) the services print the pairing link's states, the TLS server's refusals
and every TLS link that closes with a code; `win-tests.sh` sets it for ls1, ls5, ls9, ls10 and v0100u.

## v0100x (0.100.0: the findings that were fixed only in part, finished)

`qb_v0100x_tests` (offscreen; seconds; compiles `plugins/tools/transcription-model/TranscriptionModel.cpp` into the test). The checked WAV reader's cancel flag (TRANSCRIPTION-6) and
the limits of the model check's process (TRANSCRIPTION-13: a script stands for the program and prints `ulimit -v`, `ulimit -t` and its priority; the number of the limits is
`addressSpaceLimit` / `cpuSecondsLimit`). The other parts of that package have their checks in the suites of their neighbors: Cancel during the read of a file and during a model load
(`v0100g`, test switches `QB_SPEECH_READ_MS` and `QB_SPEECH_LOAD_MS` of the engine plugin; the memory rule of the check through `sysmem::setFakeRam`), the vault's streaming seal and
`Batch::stageFile` into an encrypted place with a 160 MB file whose peak memory must not grow by 100 MB (`v0990f`), the kept part's check in a thread (`v0100f`), the key store's calls without
waiting and "Stop waiting" (`v0100d`, which needs a `QGuiApplication`; `QB_TEST_KEYSTORE_ASK_MS` shortens the 3 s before the note), the hash-locked list of the German job (`models7`).

## v0100l (0.100.0: less text on the settings pages, item 143)

Needs `<build>/tool-plugins` (Speech Transcription) and the fake AI engine. Walks every section and page of File > Options (and the
writing tools' sections): no label or choice has a line over 100 characters except the AI note; every "Details..." link (object
name `detailsLink`, property `aboutPart`) opens About on the tab AI models scrolled to its part; the tab lists every catalog model
with maker and license; the moved texts keep their German translation. Translation Helper's own page is checked by its
add-on suite; without the add-on the part says it is not installed.
## The system test's full run of 0.100.0: S-E05, S-I14, X-02, S-D01e (the harness `tests/crashsafe/`)

- **S-E05** (`cs_roundtrip.cpp`, `longRun`): the freeze reports' main thread was in `ZipReader::extractAll` called by the case (each entry
  written and synced, `safesave::commit`). The case now packs its backups with a progress handler like the window's
  (`backup::setProgressHandler`, the backup in a thread of its own), unpacks in a `QThread` while it calls `heartbeat()` (as `backup::restore`
  does with the window's handler), and calls `heartbeat()` (now declared in `cs.h`) between the parts of a cycle. A freeze report of this case
  therefore names a single call of the program (a save or an opening); 12 cycles of the quick profile before the change gave three reports here.
- **S-I14** (`cs_new0100b.cpp`): the double-click places follow a pattern over the inspector's board; a place on a note (or on the overview in
  the corner, `vp->childAt`) is replaced by the pattern's next one (`k + 97`). The full profile's round 43 hit the first note before; the
  first-bad text now names the place, the widget under it, an open popup and the items there; the fact names the rounds in which Edit > Undo
  was on.
- **X-02** (`cs_process.cpp`) and the **sender** (`sender.py`): with auto-repeat off (the sender switches it off) the X server drops a press of a key
  that is down. The last key of a round killed while typing was sometimes still down in the next round (seen as "d 26,45" and "d 38" in the
  sender's log), so that key's first press there was lost. The sender now releases every key `XQueryKeymap` reports down before it types
  (all its users: the typing gates, X-02, X-03, the Live Sync cases). X-02 also waits for the focus (1.5 s on the main window, focused again up
  to three times), records the focused window every 50 ms on a thread (`FocusRecord`, the sender's clock), and runs `keylog.py`, a second X
  client that selects KeyPress on the main window and logs the text of every press; `matchSaved` lets the saved text lack only keys sent while
  another window had the focus, keys the X server did not deliver to the window, or keys pressed during the case's own Ctrl+S (round 5). The
  case checks that comparison on the finding's own text first.
- **S-D01e**: `QB_TIMING` is set for S-D01e as for S-D01 (`crashsafe_tests.cpp`), so its fact "saves while typing" is filled.
- **S-R02** (STF4): `QB_TIMING` is set for S-R02 too; the case sends the error output to `<case dir>/timing.txt`, marks each run's start and
  end there ("cs: run <n> starts/ends") and records the run's timing lines (without `modelUsed`) as the fact "S-R02 <run>: timing".
- **The typing gate** (`typingGate`, STF4): its line and its fact also say when the largest delay began (seconds after the gate's start,
  `largestAtS`) and the window thread's longest pause while the sender typed (a 10 ms timer that came late: `windowPauseMs`, `windowPauseAtS`).
  A large delay without a long pause of the window thread lies outside the program's window thread (the display server, the sender, the machine).

## New system-test cases of 0.100.0 (the harness `tests/crashsafe/`)

New files: `cs_new0100.cpp` (S-J07 to S-J11 Read Aloud, S-G05 the download window), `cs_new0100b.cpp` (S-R06, S-R07 Speech Transcription
1.11 and the add-on Transcription Model, S-I13, S-I14 the mind map, U-30 the full text of a message, S-A09 a part of the program switched off,
S-A10 a spelling dictionary), `cs_new0100c.cpp` (S-A08 Translation Helper 2.0). All are in every profile (short; S-I14 makes 20 notes in the
quick profile, 80 in the full one).

- **S-J07 to S-J11** run with the fake AI engine and a catalog of the case (as S-J01): File > Options opened by the menu, the section icon
  clicked, the sliders set by keys, the preset buttons, Add... and Play by mouse; the toolbar's Play and Stop are its buttons. S-J08 slows the
  fake engine (`QBAI_FAKE_SLOW_MS`) for the waiting note; S-J09 needs the stand-in Kokoro entry only in the catalog (the reading with Kokoro is
  S-J06's); S-J10 backs up with File > Back Up > Back Up Now and reads the backup's project file; S-J11 writes 0.99.0's keys into the settings
  before the first use of Read Aloud's settings in the process (a first start after the update) and leaves files of Pocket TTS and of
  Qwen3-TTS 0.6B in the models folder.
- **S-G05** downloads a model of the case's catalog from a folder (`QB_AI_MODEL_SOURCE` may be a folder) and answers the questions of Remove
  and Remove These Files; the voice and style packs it plants must stay.
- **Speech cases since 0.100.0 (S-R01, S-R03 to S-R05, U-23, C-26).** A recording is only a WAV file (the cases check its length and that
  its header matches the file); the text comes from `transcribeRecording` after `speechtest::installCatalogModel()` (`QB_SPEECH_FAKE` writes
  "Piece n", the fake engine the fake text). The model downloads (C-26, S-R03) go through `AiDownloads` with a catalog of the case
  (`QB_AI_CATALOG`, set before the first use) and `QB_AI_MODEL_SOURCE` naming the case's local server; a file of one's own that is no model
  is S-R07's. S-J04 and S-J07 use the drop-down's preset entries (`readAloudPreset:<id>`) and answer the question of Remove Voice.
- **S-R06, S-R07** load Speech Transcription and Transcription Model from `<build>/tool-plugins` with the fake engine (as U-23; the runner's
  main sets `QB_PLUGIN_PATH`, `QB_SPEECH_DIR`, `QB_SPEECH_FAST`). A failed transcription is a model file with `FAIL` after its header
  (`tests/speech_test_model.h`). S-R07 installs the add-on from a package the case makes (manifest of `addons/transcription-model`, its folder;
  the plug-in itself is the build's) through File > Install Update or Add-on, and switches it in Help > Add-on Manager. The add-on's test
  transcription starts `<program> --check-asr-model`: the program is `qb_crashsafe_tests`, whose main answers that command as `src/main.cpp`.
- **S-I13** sends the X server's own mouse events (xdotool: wheel buttons 4 and 5, button 3 held and moved, a click of button 3, the left
  drag of `realDrag`), so the path of a real right click on Linux (the menu event at the press, held back by the view) is the one tested. A menu
  that opens is answered by a `QMenu` waiter. **S-I14** double-clicks the board, types, and takes the note back with Ctrl+Z (every round but
  each third) or Edit > Undo by the menu while the note is still edited (the crash of S-I06).
- **U-30** clicks the footer with xdotool in a window of 820 px, then the message line under the binder.
- **S-A09** is three starts in one home (`subCase` with `HOME` set to `<case>/home-shared`): the part's package (the build's Scratch Pad in a
  package of `addons/tool-scratch-pad`'s manifest) lies in `QB_BUILTIN_ADDONS`, and the runner's main installs the parts before the plug-ins
  load, as `src/main.cpp` does. Start 1 unticks the part, start 2 finds it off and its commands gone, ticks it, start 3 finds them back.
  `QB_PLUGIN_PATH` is `<build>/plugins` only, so the commands can only come from the installed part.
- **S-A10** serves a dictionary package (made by the case with `tools/make-package.py`) from a `QTcpServer` of the case
  (`QB_AI_ENGINE_SOURCE`); unsigned packages are taken by test builds.
- **S-A08** needs the Translation Helper's own plug-in and a stand-in of its engine: `tests/crashsafe/tp-standin` builds the plug-in from the
  add-on's source with `TP_TEST_SWITCHES` and `libqb-tp-engine.so` from the add-on's `tests/LockingEngine.h` (the real engine's locking,
  answers by what the model is told, a load and a batch as long as the case sets through `qb_tp_standin_set`). `tools/run-crashsafe.sh` builds
  it into `<build>/tp-st` when S-A08 is chosen (seconds with the compiler cache); without it the case says SKIP. The runner's main sets
  `QB_PLUGIN_PATH`, `QB_TP_DIR` and `TP_TEST_CATALOG` (`tests/crashsafe/tp-standin/catalog.json`: the two Qwen3 models as files of 4 bytes).

**Windows** (`plat::notOnThisPlatform`): S-I13 and U-30 (the X server's mouse), S-A08 (the stand-in is built for Linux) and S-A09 (the
part's package carries the Linux plug-in) say SKIP there; the other new cases are left to the Windows run, as S-J01 to S-J06.

**Fixed in the harness**: `tests/crashsafe_tests.cpp` did not compile since the speech audit (it used `QB_APP_VERSION` without `AppInfo.h`);
`tools/run-crashsafe.sh` called `packaging/build-addons.sh`, which moved to `packaging/linux/` (so the add-ons of [A] and [S] cases were never built
by it).

## v0100d (0.100.0: the key store's wait, S-Z01)

`qb_v0100d_tests` (no windows, about 5 s; needs `dbus-daemon`, else it is skipped). It starts a private session bus and a second copy of itself (`--silent-wallet`) that owns
`org.kde.kwalletd5` and `org.kde.kwalletd6` and never answers a call; with `QB_TEST_KEYSTORE_TIMEOUT_MS=1500` it checks that `KeyStore::system().write` ends with `Failed` and a
sentence after the wait, that the event loop keeps running meanwhile, and that read and remove then fail at once (the key store is not asked again in the session).

## v0100a (0.100.0: Live Sync faults, part a)

`qb_v0100a_tests` (under xvfb, a few seconds; the wallet part is skipped without the encryption pack's Argon2). The editors of a project whose
follower is read-only take no keys and take them again when the follower may write (S-F06, text and notes editors, shown again); `SaveBatch::stageFile`
copies a file of more than three MiB into place byte for byte (plain and as stored; nothing in place before the commit, no temporary file left, the
later of two stagings counts, a missing source is refused; AU-25); the wallet's entries replace, remove, survive closing and a change of the master
passphrase (AU-26). The faults themselves are shown by the system test's cases S-F04, S-F05, S-F06, S-F07, S-F08 (`tools/run-crashsafe.sh S-F04 ...`);
on a machine where another run uses display :90, copy the script with another display number.

## ls5 (0.99.0: Live Sync, the service and the windows)

`qb_ls5_tests` (needs a display, e.g. under xvfb; `QB_LS5_PART=<part>` runs one part, among them `switchoff` (0.99.0 audit AU-15: with Live Sync off a shared project opens read-only and starts no service; the suites that start service processes set `QB_LS_SWITCH_ON=1`) `encrypted` (AU-13) and `newproject` (0.111.0: the welcome project is made, shared at once and joined); the service and window parts need the encryption pack with Botan TLS and are
skipped without it; the last part starts the built program `quillbinder --live-sync-service`, so build the `quillbinder` target
first). Checks: the registry (two registries of one folder see each other, the claim of one host session per project, a damaged file
kept aside); the gate's service scope (a write inside it reaches the disk, a window's write inside it is captured); change sets
as units (an edit per document, a created document with its text in one unit, the project file never sent, derived files left out);
the local link; the status model (the fake, then the service's real one: states, participants and what they edit, lock holders,
an open edit request, "not connected"); two `Service` objects in one process on localhost (own folders, ephemeral identities):
pairing with the code, sharing, joining, two windows editing different chapters, the host's `Project` recomputing counts and the
list of documents, the replica equal to the host's folder, an edit request and the hand-over, the host going away; a `MainWindow`
of a shared project (the in-process service): the first key waits for the lock and is typed after the grant, a remote commit in an
open document, the other device refused a lock held here, close and release; a service process reached through its socket;
who hosts through the service (a planned hand-over between two in-process services, a window on each side, the commit ledger, an
unknown device announcing hosting shown in the status model, a failover with a `ManualClock`); and two real service processes
(identities made by a first short run, `peers.json` and the registries written by the test): hand-over, a commit through the new
host, the new host killed, the failover after about 30 s of real time (this part takes about 40 s). Also: the real screens of two programs in one process (pairing window with matching codes, Share This Project, Hosted Projects access, Join window, copy opened as a follower); its second half (parallel edits of two documents, an edit request with Decline and its restarted waiting time, Take Over with the protective snapshot and the old holder's unsent text kept as a draft) is part of the normal run. `QB_LS5_PART=<small|services|hosting|window|screens|encrypted|process|processes>` runs one part.
Pitfalls: services of one test process share the gate and the vault (they are one program); a window must be given the follower
before `Project::open`; the TLS peers are on 127.0.0.1 with port 0; `QB_LS_PORT`, `QB_LS_IDLE_MS`, `QB_LS_NO_DISCOVERY` are the
service process's test switches (`QB_LS_PEERS="<device id>=<address>:<port>;..."` gives the addresses where discovery is off).
## ls6 (0.99.0: Live Sync, who hosts)

`qb_ls6_tests` (no display; about 20 s, nearly all of it Botan signing; skipped except the drafts store without the encryption pack
with Botan TLS). A `World` has N devices in one process, each with its own `DeviceIdentity`, folder, `FakeBackend` (the interface
the service implements: seq, state hash, start and stop hosting ...) and `Authority`; `Net` is a fake network (messages are queued
and delivered by `pump()`, pairs can be cut, message types dropped) and `step(ms)` moves one `ManualClock` and sends the heartbeats
of the connected pairs. `checkInvariants()` runs after every delivered message: at most one host per epoch, at most one proof per
epoch in all chains, and (`strict`, no partition) at most one device hosting at a time. Checks: membership records and their
successors, proofs and chains (majority table 2:0, 3:2, 4:3, 5:3, votes of the lost host and duplicates not counted), the handover
with all states and an abort, the handover killed at each of ten kill points (`Authority::setKillHook`: the object stops at a named
point, the test makes a new one from the same folder) with the old host or the target down for 0 s and 45 s, a lost DONE, a retired
host that restarts, failover of two devices (29 s no, 31 s yes) and of three to five (1:2, 2:1, 2:2, 2:3), a vote that survives a
crash, unknown devices and forged proofs, a reader's own failover with a list it signed itself (refused at the host and at a member; the
host's newer list with its chain and a hand-over to a device only that list names still taken; second audit AU-12, seen to fail without
the fix), Stop Sharing (the host's last list ends it for the others: no takeover after 40 s, nor after a restart; a last list signed
by another member is not taken; AU-17, seen to fail without the fix), reunion with drafts per document and author, the drafts store and ledger, the handback
after 60 s (not before, not without sync, not while busy). Seven of the checks were each seen to fail with its code taken out
(majority, the stored RETIRED, the stored vote, the member test, 60 s, the drafts, 30 s, the hash test).
## ls10 (0.99.0: Live Sync, the networking behind the failover rules)

`qb_ls10_tests` (under xvfb; about 4.5 minutes; needs the Botan TLS pack and the program `build/quillbinder`; `QB_LS10_PART=<mesh|names|locks|revoke|firstcall|pairagain|joinpath|stopshare|failover|partition|handover|crash>[,...]`
runs one part, `QB_LS10_TRACE=1` traces the service processes). In one process: direct links between two clients that paired only with
the host, a non-member refused, a member of one project refused for another (link and join), no project list for a member, a forged
presence message ignored; names that reach existing sessions (peers, locks, the signed list, the host's name) without control
characters; a hand-over that keeps every lock (same lease, new epoch), the grace (a request waits, a returning editor first, the waiting
one then refused; after a failover only what clashes with the locks held before waits), the grace after a host's restart; Remove and access None at once (part `revoke`, second audit AU-11: the signed list and membership.json
without the device, its connection and lock gone, no new join, pairing again, Reader loses its locks and joins again as a reader; seen to
fail without the fix); after a break the host is called first at the address that worked last, not at another one where nobody answers
(part `firstcall`, 0.112.0; seen to fail without the fix); a project id from a paired device that is a path (part `joinpath`, AU-14: not listed, not joined, not kept in the
registry, a copy's folder that holds something not reused; seen to fail without the fix); Stop Sharing on the host (part `stopshare`,
AU-17: both others stop at once, keep their copies, say so, none hosts; seen to fail without the fix). With three service processes on localhost: a failover of three devices (votes over
the direct links, the third follows by the signed address, re-locks in the new epoch), a 2:1 partition with the old host alone (it keeps
hosting, reunion with drafts per document, folders equal, nothing merged, the handback after a minute), a planned hand-over while an
editor holds a lock, and crashes (`QB_LS_KILL_AT`): the next target right after it stored ACTIVE, the old host during the reunion after
its drafts and after it stored the new epoch. Each safety check was seen to fail with its code taken out (the member trust with the
project check, the project check, the project list, the presence signature, the join guard, the name cleaning, the lock adoption, the
grace, its clash test, the grace at a restart, the single start at a restart; the reunion's resync and the restarted target's state failed before
their fixes).

## ls9 (0.99.0: Live Sync, the integration finished)

`qb_ls9_tests` (under xvfb; about 1.5 minutes; needs the Botan TLS pack; `QB_LS9_PART=<start|wiring|asks|drafts|close|hosting>` runs one part; `start`, 0.99.0 audit AU-16: the wallet and passphrase questions come before the service starts, in the program and in the service process). The host's backups
and snapshot jobs through the service (a request of the host's window and of another device, the state on both, the backup folder of the
writer, snapshot jobs of both windows, a structure change then a snapshot job then the project file still holds the change, a cut-off job
published at the restart); a window's attach answer followed at once by a state; the Decline / cancel / unlock behavior of the holder's bar;
recovery drafts in a real window (Compare, Keep as Copy, Take Over with its snapshot, Delete asks, no window); closing the last window of
a hosted project asks; keep hosting with a real service process started from the test program's data folder and key file, a window of
the test attaching to it, a change committed by it, the take-back by `W_STOP`. Mutations tried: the host's Project stale, the Decline ending the
bar, the attach answer not taken in at once: each fails its check.

## ls8 (0.99.0: Live Sync, backups, snapshot jobs, the security sweep)

`qb_ls8_tests` (no windows, under xvfb like the others; about 10 s; the TLS cases need the encryption pack with Botan TLS). Real
`Project`s as hosts (`HostBackup` beside `HostSession`), clients over `MemLink`. Checks: the copy at one commit (hard links, copy
fallback, nothing of `livesync*`, a commit after the copy leaves it alone); a backup while commits keep coming restores to exactly the
host's files at the commit the status names; the state a client sees (running, done, the last success; a reader too; HOST_BUSY
for a second request); failures (unusable backup folder, a file that cannot be copied, no room, unreadable files, a host that
stopped while running) are never "done" and keep the older backups; snapshot jobs (take, rename, delete, roll back, protective
snapshot before a takeover, LOCK_HELD, LOCK_NEEDED, READ_ONLY, the program's own `snapshots::take` of a follower going to the host);
a job cut off between its files and its commit; restore as a new project; the security sweep (unpaired device, wrong certificate,
oversize and unknown frames, rate limit, traversal in jobs, a replayed message, a hostile event, manifest and blob).
Measurement (0.100.0, item 132): `--measure <folder> --docs <n> [--pad <bytes>] [--text <bytes>] [--encrypted] [--host-time]` keeps the real project in the host
(`ProjectHostBackend`, wrapped in a timer) and writes "host: time per commit" lines (the project file's work, the ledger of 10,000 authored commits, both
together; p50, p95, p99, max in microseconds) into `results.txt`; `--pad` gives every document a synopsis of that size (the project file grows), `--text` fixes the
size of every text. Without these options the measurement is as before.
The tests' locale (0.100.0, item 131): `tests/test_locale.cpp` is added to every test program by the last lines of `tests/CMakeLists.txt` and sets the default locale to C
before `main`; a check that needs another locale sets it itself.
Measurement: `qb_ls8_tests --measure <folder>` starts the host and two children (`--ls8-typer`, `--ls8-watcher`) and writes
`results.txt`; it is not part of the runner (it takes a few minutes and its numbers depend on the machine).

## ls7 (0.99.0: Live Sync, the interface)

`qb_ls7_tests` (needs a display; runs under the runner, a few seconds). Everything runs against `FakeLiveSyncControl` (`ui/LiveSyncControl.h`: the calls are noted in `calls`, the model's calls in `status.calls()`; the suite fires the signals). Checks: Live Sync off shows nothing (button, tab, bars, marks) and is off by default in the stand-in; the options page (switch, name, hosting, devices with Remove asking first, the folded parts, the line on where the keys are kept and the warning about plain files and ZIP backups, the page between Encryption and Extras); the button in its five states (own icon each, text, accessible name, tool tip) and the worst state with no shared project; the menu for host, client, not shared and a closed project; the inspector tab; the binder's three marks; every bar and its buttons; the pairing, join, hosted projects and recovery drafts windows (non-modal) with their buttons; the wallet's dialogs and the handler through a real wallet in the test's data folder; the inspector's picture removal and the project's look through the gate in a follower. Pitfalls: windows that ask a question go through `dialogHooks()` (confirm, input, pick), which the suite sets; the menu audit for the button's menu is in `m13` (it puts the button's actions into a menu bar of its own); the main window's own audit on a shared project needs the service of work package 5.

## ls4 (0.99.0: Live Sync, the protocol)

`qb_ls4_tests` (no display; runs under the runner, about 1 s; the TLS part needs the encryption pack with Botan TLS and is skipped
without it). A `World` has a `HostSession` on a small project folder, `ClientSession`s joined by `MemLink` pairs and a
`ManualClock` that the test moves (`advance`); `settle()` lets the in-memory frames arrive. Checks: the message types, the validator
(also 3000 random objects), units; the lock matrix of the design for every pair, all or none, leases (not reachable at 10 s, expired
at 30 s, renewed by a heartbeat, no idle release), generations never reused after a restart, a generation block that cannot be stored,
takeover; edit requests (20 s, a decline restarts it, a takeover only after it); the manifest; blobs (several frames, resume, hash
and size, 2 GiB, free space, a partition); the outbox (restart, drafts, damaged entry); the sessions over MemLink (join, a commit
written in one batch with state and log, own commit written from the event, repeated operation id, lost result, restart, UNKNOWN_OLD,
holes and replay, GAP and a copy by manifest, repair, offline outbox, two requests at once, structure beside text, trash needing
the documents below, reader, leases, the takeover with its snapshot, hand over, unreachable holder, host restart and the re-acquire
rule, traversal, reserved names, case collisions, symbolic link, 240 bytes, wrong epoch and base, all or nothing, 512 KiB, no space, a
failing write, replayed message); and one run of two programs (the test starts itself with `--ls4-child`) over TLS on localhost.
Pitfalls: the frame reader's limit of 200 control frames per second counts real time, so a test must not move the clock by many
minutes in one go (heartbeats are frames); a `MemLink` pair is a child of the host, so a client must be cut before its host is deleted;
a test that sends and then changes the host's switches must `settle()` between.

## lsroute (0.99.0: the last writers behind the gate)

`qb_lsroute_tests`: with Live Sync off an emptied board, a removed object and its picture are removed from disk as before; in a
follower the removal of the mind map file, of an object's file and of its picture, and the folder of a failed import are captured
and the files stay on disk (each check fails with the old `QFile::remove` / `removeRecursively`).

## ls3 (0.99.0: Live Sync, the core write gate)

`qb_ls3_tests` (needs no display; runs under the runner): the path classes (a table of 30 paths, the rules of section 3.5 of the design:
reserved names, 240 bytes, case collisions, symbolic links); Live Sync off (the same writes, the batch, the journal, no `livesync`
file, the extra batch files of a save and their failure); the gate on its own (every write call into a follower's folder captured
and nothing on disk, a device-local file written, an unknown path refused, the vault's backstop, suspended capture, a batch committed
and dropped); a follower's `Project::open` with one scripted action per write path (a text, notes, structure, settings, an object,
a picture, a deleted document, window state) and the second save without a conflict copy; the operations (`diffIndex`, `applyToIndex`,
`applyToProject`) on a scripted change and on random edits (3 seeds, 40 rounds); the reasons and `DocumentStore::reload`; an encrypted
replica (plain bytes captured, the sealed files unchanged); the source audit (`kAudit`: every file of `src/` that writes or removes
files must be listed with how it reaches the gate; add a new file there). `QB_LS_STRICT` is set to 0 by the suite.
## mmfmt (0.99.0)

The mind map as a target of the format bar (`NoteFormatTarget`): the interface is found from the widget with the keyboard, one and three notes (bold, italic, underline, strike, color, size, alignment, clear), one undo step named after the change, the mixed state, the right-click colors and border on three notes, and a note in editing (only the selected words). Needs no main window; the wiring of the bar lives in `MainWindow`.

## Texts with numbers and the English Alt letters (0.99.0, the translation check)

`qb_fixes_tests` (last block): twelve source texts with `%n` read right in English for 0, 1, 2 and 5 (through
`QCoreApplication::translate`, so the `EnglishPlurals` translator of `Language.cpp` is part of it), the helper
`language::englishPlural`, and a scan that the old piece texts are gone from the source (it needs `QB_TEST_SOURCE_DIR`,
set for this suite in `tests/CMakeLists.txt`). `qb_m13_tests` (menu audit): "the English source texts of one menu share no
Alt letter" reads the text of each entry as the source wrote it (`qbMnemonicFrom` of `fixMnemonics`, see ui.md) and lists
every clash with `English letter clash:`. The add-ons' entries count only when the add-ons of the build are installed
(`build/addons-dist`): a build without them does not see the entries of Writing Tools, and "every menu place the manual
names is in the menus" fails there too (the add-ons' places).

## The system test on GitHub, in shards, and the harness for Windows (0.99.0, item 124)

**The workflow** `.github/workflows/system-test.yml` ("Linux system test"): by hand (Actions > Run workflow, on any
branch; optional inputs `profile`, `shards`, `cases`) or by a push to `linux-st/**`; never for a pull request or an
issue, no secret (only the run's own token, which writes the pre-release). What to run is in
`tests/crashsafe/system-test-run.txt` (`shards`, `cases` (empty: all; ids or groups such as `S-T`), `profile`
(quick, full, smoke), `minutes` (the time of one machine's cases)); an input overrides it. Jobs: `plan` (reads the file,
announces the run on the pre-release `linux-st`, "not for downloading", a new run replaces what is there), `build` (as
the job `tests` of release.yml: setup, FFmpeg and whisper.cpp from their caches, the compiler cache, the build with
`-DQB_TEST_SWITCHES=ON`, the add-ons; the build folder without objects goes to the shards as one artifact),
`cases` (one machine per shard: Qt and the test tools by `tools/cloud-setup.sh`, the cases of its shard through
`tools/run-crashsafe.sh`), `finish` (joins the summaries). Everything runs in the container `ubuntu:24.04` as root, like
the release tests (root: the cases that mount a file system or test permissions need it; whether the runner allows the
mount is not known: such a case names it in its own result).

**The split** (`tools/system-test-shard.py`): reads `qb_crashsafe_tests --list` (the estimates of `cs_list.cpp`; quick,
full, smoke = half of quick plus 30 s) and gives each case, the longest first, to the shard with the least load (plus 40 s
per case for the display and the verify step); deterministic. U-17 reads what S-W14 wrote, so it goes into S-W14's
shard. U-06 collects the messages of the cases of its own results folder: in a shard that is only the shard's cases.
Twelve shards is the default; the session's full profile took 13 to 14 hours on 2 cores, and the estimates sum to what
the tool prints with `--plan`. The GitHub machine has 4 cores; the typing gates measure real time and may differ from the
session's numbers: read their lines before the rest.

**Reading the results** (the pre-release `linux-st`; its notes say `status=running`, at the end `status=done`):
`<run id>-st-summary.txt` first (totals, the shards that left nothing, then every shard's lines), then per shard `<n>-st-summary.txt`
(`result:` line, then the runner's line per case: `<id> rc=.. verify=.. pass=.. fail=.. time=..s <state>` and its FAIL
lines) and `<n>-st-logs.tar.gz` (per case `case.log`, `verify.log`, `result.line`, `facts.json`, crash reports; pictures
only for cases with a failure), `st-build-summary.txt` and `st-build.log`. A shard whose budget (`minutes`) ended before
all its cases ran says "left" in its summary; give such a run more shards or minutes. Tests of the tools:
suite `stshard` (`tests/system_test_tests.py`, Python only, no build).

**The harness for Windows.** `tests/crashsafe/cs_plat.h/.cpp` is the one place of what differs: the program's path
(`quillbinder.exe`; `QB_CS_PROGRAM` names it), python, the sender (`sender_win.py`: the same arguments and log as
`sender.py`, Unicode key events by SendInput, the clock of `std::chrono::steady_clock`), the hard end
(`TerminateProcess`), the request to end (`WM_CLOSE`), a crash (the program's own `QB_TEST_CRASH=access`), windows and
keys (EnumWindows, SendInput), screenshots (Qt's grab), the mouse drag, and `notOnThisPlatform`: the cases that rest on
LD_PRELOAD, root, mounts, POSIX permissions or shell scripts say SKIP on Windows (a first list, to be refined by the
Windows run). There is no Xvfb on Windows: the cases use the runner's desktop. The Linux halves are the commands the cases
used before, moved unchanged; suite `stshard` fails on a POSIX header or call outside a `#ifndef Q_OS_WIN` branch. The
Windows target is built only with `-DQB_SYSTEM_TEST_WINDOWS=ON`. Not compiled or run on Windows here: the first Windows run
compiles it. Pitfall: in the mouse drag the event loop must run between the steps (the dragged program is the test
itself), so the Windows version waits with `settle`, never with `Sleep`.
## ls1 (0.99.0, Live Sync work package 1)

`qb_ls1_tests`, no display, about 2 s, needs the encryption pack with Botan TLS (the Live Sync parts are skipped with an old pack). Checks the wallet (file
holds nothing in plain form, wrong passphrase, a changed byte in the sealed part or the header, header limits, changing the passphrase, a failed write)
and the key store's fallback (no store and no handler: `NoBackend` as before; handler asked once; wrong three times; cancel), the device identity (keys,
restart, lost certificate, lost or damaged key, no key store), the frames (every limit and error code, the rate limit with a fake clock), the peer store,
`MemLink`, TLS 1.3 on loopback with pins (paired, removed, wrong pin, unknown key with the window closed and open, TLS 1.2 refused, plain bytes, HELLO
timeout and wrong id, frame errors over TLS, the listener's limits; the listener frees closed links, also 12 refused ones of an unpaired key, and
closes one without a first frame in time: second audit AU-19, seen to fail without the fix), pairing (codes, window, one at a time, three attempts, five windows, mismatch,
relaying and playing man in the middle, a reveal that breaks the commitment, over TLS and then with pins alone).

## New system-test cases of 0.99.0 (item 124, the harness `tests/crashsafe/`)

New files: `cs_enc099.cpp` (S-Z01 to S-Z08 and `encryptionSetUp`), `cs_new099.cpp` (S-H01 to S-H06 handwriting, S-G01 to S-G04
model rule, S-S01 to S-S03 small interface, X-14 and X-15, X-16), `cs_new099b.cpp` (U-21 to U-26), `cs_new099c.cpp` (S-J01 to S-J05, Read
Aloud with the fake engine; the case writes its own catalog and the voice clip; `QB_AI_ENGINE_LIB`, `QBAI_FAKE_CARDS` and
`QB_AI_CATALOG` are set by `crashsafe_tests.cpp` for ids starting with `S-J`; U-23 gets the fake engine, the tool plug-ins and
the fast speech switch). X-13 (encrypted kills at the text, the `.qbx` and the snapshots) is in `cs_faults.cpp`.

**The encrypted variants** (suffix `e`): C-34e to C-38e, S-D01e, S-D05e, S-Y01e to S-Y03e run the base case with
`ctx().encrypted`: `setUpProgram` makes (or finds) the run's key folder, imports it into the device ring, and
`fixtureCopy` encrypts the copied project (a `.scriv` copy stays plain: the Scrivener format is not encrypted). The harness's
`readText` and `writeText` read and write sealed files through the vault while the project is open; once it is closed a
sealed file can only be compared byte for byte. `verifyCase` reads the settings through `vault::plainPath`. Memory key store
(`QB_TEST_KEYSTORE=memory`), so no case touches a real key store. Estimates: about 1.3 times the base plus 10 s. There is
no S-Y04e: the real programs of that case would need a way to seed their key store from outside, and `twoComputers`
looks into plain files; both would change the program or the case.

**Pitfalls found.** The pen's "in use" state ends only after an out-of-range sample and a clock step (`PenInput::setClock`);
the left-handed zone needs `clearInk()` and a settle before the next stroke; a gpg-agent keeps a passphrase, so the wrong
attempt comes first (S-Z06); the program refuses the recovery secret as a device key, so S-Z04 opens with gpg and `restore`;
a compile temp file `.docx.part` is removed only when more than an hour old (X-16 plants one of 2 hours); an encrypted
project names a conflict copy of the project file `<name> (other version ...).qbx`.

Quick times of the new cases (this machine, 2 cores, xvfb): see the results of the session's run; the estimates in
`cs_list.cpp` are what the shard split uses. With them the plan stays at 12 shards of about 60 minutes (budget 200).

## Live Sync in the system test: the family S-F, and U-27 to U-29 (0.99.0)

`cs_livesync.cpp` (S-F01 to S-F08) and `cs_new099d.cpp` (U-27 to U-29). **S-F01** pairing through both windows (Options > Live
Sync > Pair a Device on one, Join a Project > Pair a Device > Connect by Address on the other, the six digits compared, Codes Match
on both), sharing, joining, both write in different documents at once (key events into one editor, the X server's keys into the
other for its last part), the binder's tips and the bar over a document held elsewhere, both programs closed and started again;
**S-F02** Ask to Edit, Decline ten seconds into the wait (no Take Over 14 s later, Take Over about 20 s after the decline), Take
Over while the holder types (the snapshot "Before takeover by ...", every key typed before it kept, the draft in Recovery Drafts);
**S-F03** the host's program killed 4 to 15 s into a stream of commits (3 rounds, 8 in the full profile): the text file left is old
or new, every JSON file is whole, the project opens, the program starts again, nothing confirmed is lost (the copy's text at the
kill is what the host had confirmed), the rest arrives; **S-F04** three programs (four in the full profile), the
host killed, the next by priority hosts, the third follows, editing goes on, the old host started again behind a block
(`ls-block.txt`, `QB_LS_BLOCK`), writes one chapter alone and one that is also written on the other side, the block lifted: it follows, the first chapter is in the
project everywhere, the second one is asked about and answered in the bar, the folders are equal, the handback after about a minute; **S-F05** Remove a device (it gets no copy when it tries to join), Stop
Sharing (the others' windows take keys, then closed and opened: copies of their own); **S-F06** Live Sync turned off in Options on
both, then the shared project and the joined copy opened with the program as it is installed (no Live Sync switches): read-only,
nothing reaches the folder, no TCP listener and no UDP socket of the program, no service process of that home; **S-F07** an
encrypted project shared, both write, every file of both folders encrypted, the host's program closed and started again (hosts
again, the other connects again); **S-F08** one chapter written on two devices (a takeover): the bar, Compare, the compare window, Keep Both; **S-F16** (0.111.0) a device
away from home writes alone, is closed and opened again there, and meets the other one, which wrote in the meantime, too.
**U-27** three of four mind map notes, the format bar's Bold, Italic and Center by mouse (one undo step each, neutral on a mixed
selection, kept in the file); **U-28** Navigate > Inspect before and after Turn on Live Sync in Options (the entry is listed, chosen
by mouse, the tab shows; gone again when it is off); **U-29** View > Themes > Dark Mode (the question about colors of one's own:
Use the Theme as It Is), Help > Welcome Project, every piece of text of every document 4.5 : 1 (a piece with a color or background
of its own measured on the painted picture: the display blends highlights and recolors links), every note of its mind map.

**Real programs.** Every device is `quillbinder` with a home of its own (`HOME`, `XDG_DATA_HOME`, `XDG_CONFIG_HOME` under the case's
work folder; the case's settings copied, then `livesync/enabled` and `livesync/deviceName`), a file key store
(`QB_TEST_KEYSTORE=file:`), a port of its own (`QB_LS_PORT`), no discovery (`QB_LS_NO_DISCOVERY`) and the others' addresses
(`QB_LS_PEERS`): since this family the program's own service honors these three switches as the service process does (test builds,
`LiveSyncServiceControl.cpp`). A device's key and id are made first by a service process of that home (`QB_LS_SWITCH_ON`,
`QB_LS_IDLE_MS=300`); its certificate in `device.json` gives the id. Pairing is written into `peers.json` (every device with every
other) except in S-F01; sharing and joining go through the windows in every case. Text on disk is read from `content/<id>/text.md`
with whitespace folded, or from a copy of the folder opened as a project; encrypted folders are added to the case's vault (read only).
The sockets are listed with `ss -H -l -n -t -u -p` where it is installed, else from `/proc/net/{tcp,tcp6,udp,udp6}` and the socket
inodes of `/proc/<pid>/fd` (the container `ubuntu:24.04` has no `ss`; the case says which it used). No case of the family needs root.

**The driver** (`tests/crashsafe/driver.cpp`, `<build>/tests/libqbdriver.so`, Linux only): loaded with `LD_PRELOAD` when
`QB_CS_DRIVER` is set (never in a `--live-sync-service` process), it serves the local socket `qbdrv-<pid>` with one JSON object per
line: `ping`, `windows`, `texts`, `find`, `click`, `trigger` / `action` (a menu command by object name; its menus get `aboutToShow`
first, as when they open), `input` (an input dialog), `msgbox`, `combo`, `items` / `pick` (a list or tree by object name; `last` takes
the last match), `binder` (the rows and the tips on their right end: the lock marks), `show` (a click on a binder row), `editor`,
`focusEditor`, `type` / `typing` (key events into the main editor at a rhythm, with pauses; since Android 0.109.1 `typing` also
says how long ago the first and the last key were typed, and the last key of a `word`, on the program's own clock), `watchWords` /
`seen` (Android 0.109.1: when a word first showed in the main editor, looked for every 10 ms), `key`, `lineEdit`, `close`, `prop`,
`grab`. Qt only: the program's own classes are not reachable from a library, so the driver sees what the writer sees. A click is
made after the answer is sent, and the button is looked up again then (the bars are built anew at every change of state). On
Windows the family is skipped (`plat::notOnThisPlatform`).

**Pitfalls.** The arguments of a call are evaluated in no fixed order: `check(waitFor(... fills d ...), what, d)` read `d` before the
wait (every such check is now a wait, then a check). A document held by another device is not set read-only: the lock gate holds
the key and drops it when the lock is refused, so the cases check that a key changes nothing. The driver's typing counts as running
during its pauses too (else a wait ended in a pause and the next typing ran into it). Pairing by address keeps no address: without
discovery, Join a Project finds a paired device's projects only through `QB_LS_PEERS`.

## welcdark (0.99.0)

The welcome project (English and ten translations, made from `resources/welcome`) on the light and the dark board that every theme leads to: text of each mind map note against its fill (or the shape under it, or the board) 4.5 : 1, borders and lines 3 : 1. Pitfall: a note with a fill but no text color of its own takes the board's text color, light on a dark board, so a pastel fill needs `textColor` and `borderColor` in the outline (the program itself does not choose text by the fill). Pictures of the board go to the shots folder. 33 checks.

## v0990m (0.99.0)

`qb_v0990m_tests`: Speech Transcription 1.10 with the fake libqbai of `v0990h` (`QB_AI_ENGINE_LIB`, `QBAI_FAKE_CARDS` with two
cards). STF4b (0.100.0): the options page is made with the engine forgotten and `QB_AI_ENGINE_LOAD_MS=1500`: it must be made within
0.7 s with the device list disabled and saying "Checking ..." (screenshot `00-options-checking`), and the list fills by itself. The add-on is loaded from `<build>/tool-plugins` (`QB_PLUGIN_PATH`, `QB_SPEECH_DIR`: build the targets `qb-speech` and
`qb-speech-impl`; no package needed). Checks: version 1.10 and `ToolModels`; the manifest's `minApp` and `offersFor` (a 0.95.0
installation gets 1.10 only with the program update); the options page (the program's AI panel, no fields for threads and
unloading, the device list Automatic / processor / the two cards, the new option); a live recording from the sample through the
fake engine (its text, the card chosen by Automatic, the registry entry, `keepRunning`, the model kept between recordings,
the program's unload request, a chosen card and the processor); Insert at Cursor (whole text, marked part, one undo step
each); Write into the text as I speak (off, on); Android's default through `QB_SPEECH_ANDROID`. Screenshots `01-options`,
`02-insert`, `03-write-as-I-speak`. `QB_V0990M_REAL=<ggml model>` runs one live recording through the real engine (`<build>/qbai/libqbai.so.1`, from the engine pack) instead (see the
`ggml-tiny.en.bin` is enough, never committed; the add-on's model check refuses English-only models, so `v061`'s `QB_SPEECH_MODEL_FILE` needs a multilingual one).

## v0100c (0.100.0, P3: Read Aloud's engine and core)

`qb_v0100c_tests` (no window; the fake libqbai of v0990h): the C interface version 3 (temperature and `stretch_pitch` at the table's end, versions
1 and 2 still served by their sizes), the one model of the catalog, the settings (migration from 0.99.0, the removed model files with path and
size), the synthesis options reaching the engine (temperature unset = not set, seed, speed, pitch), the pause scaling on synthetic audio
(`ReadAloudAudio`: gaps found by their level, scaled, speech left alone, robust against noise, silence and very short input), the style
packs (`styles.json`, a bad zip, a foreign file, the clip chosen by emotion and expression, the voice pack as fallback), the pronunciation
list (`core/Pronunciation`: whole words, case-insensitive, one list for all languages, applied before synthesis; in the project file, the
backup, the encrypted project and the Live Sync diff), `modelUsable()`, and the waiting signal. One real-model check runs when `QB_V0100C_REAL_DIR` (a folder with `talker.gguf` and `tokenizer-12hz-Q8_0.gguf`), `QB_V0100C_REAL_CLIP` (a reference clip, .wav) and `QB_V0100C_REAL_CLIP_TEXT` are set and `<build>/qbai/libqbai.so.1` is the real engine; otherwise it prints a "skipped" line.

## v0100s (0.100.0 and 0.102.0: the fallbacks of a reading)

`qb_v0100s_tests` (no window; the fake libqbai and the stand-in for libqbvoice): Automatic without the small voices' engine, a load refused by the memory
rule or failing otherwise, another model taking over in the same reading, both reasons told when both fail.

## v0100o (0.100.0, audit fixes: AI models, downloads, Read Aloud)

`qb_v0100o_tests` (a window; the fake libqbai of v0990h; a local HTTP server and a catalog written by the suite, one block per finding named in its heading): leftovers without a provider (voice and style packs and links are not offered, a link
is removed itself), the confirmation of "Remove These Files", the memory sentence and a graphics card that fits, the style pack downloaded and unpacked, an error page (503) never written into a kept part and a part bound to its file,
the private engine folder (a planted link is not followed), the window answering while a kept part is hashed (a timer ticks during the call), a removal reaching `AiDownloads::changed`, the engine line's progress and its buttons, the
catalog's addresses (no `resolve/main`), the memory rule of Read Aloud (an installed model is chosen when the memory is short, a loaded one fits), the pronunciation list's limits and speed, non-numbers in the audio, the notices of the engine
package, and the page's engine choice (Automatic / Qwen3-TTS / Kokoro in the form's engine row, the reason line, the lists, the hidden controls, the message when Kokoro takes over). `xvfb-run -a build/tests/qb_v0100o_tests /tmp/shots`. The tablet fit entry `readaloud` covers the page (not run here: it needs `-DQB_MOBILE_PREVIEW=ON`).

## v0100j (0.100.0, P5: Read Aloud's page, voices (presets), pronunciation dialog)

`qb_v0100j_tests` (needs the fake libqbai of v0990h: `add_dependencies(... qb-fake-qbai)`; a catalog of the one model and a style pack with a clip per point written by the suite): the update from 0.99.0's
settings (voice and style become a built-in preset), the presets without a window (18 built-in per language, ticks, hide and show, own presets added / changed / copied / removed, built-in
ones protected, per language, kept in the settings), the page's controls reaching the engine (liveliness, seed, pitch, speed, the pauses, all 25 points of the emotion x expression grid
choosing their own clip), the page's preset buttons and list, the toolbar's drop-down (ticked presets only, a choice sets the voice), the removed-model list wired into the download window,
the pronunciation page and dialog (the project's list, hints for seven languages, Play reads the respelling as it is, struck through without a model and a click opens the download window),
the twelve points of File > Options in the normal and the small interface (names fit their cells, the row needs at most 700 px), and the page opened with Play pressed, the model absent and
present (item 134). Screenshots `page-default`, `page-presets`, `pronunciation-dialog`, `play-opens-download`, `options-read-aloud-*`, `options-pronunciation-*`.
`xvfb-run -a build/tests/qb_v0100j_tests /tmp/shots`. The tablet fit test has the entries `readaloud` (File > Options > Read Aloud) and `pronunciation` (the dialog).

## v0990n (0.99.0, item 114: Read Aloud)

`qb_v0990n_tests` (a window; the fake libqbai of v0990h with its fake sound output, so nothing is played): the choices and sentence splitter,
the model order and fit, the toolbar by system (Android through `Config::forceAndroid`) and size, the first click that opens the
page (the modal Options window is closed by a timer), reading from the cursor and of a marked text, the sentence highlight, pause,
stop, typing stops it, nothing written to disk, the Voice menu with the reasons of the greyed entries, Qwen clips, the unload of the
model after the idle time (a short interval) and its reload, the look-ahead limit (2, or 4 for a model slower than real time),
cancel while a sentence is made, the device choice reaching the model, the settings page (greyed languages, fit texts, speed test
through `QBAI_FAKE_SLOW_MS`), no sound device (`QBAI_FAKE_NO_SOUND`). Screenshots `toolbar-window`, `voice-menu-*`, `settings-page*`, `options-read-aloud`. A real Pocket TTS
smoke test was not made (no model in the session).
STF4b (0.100.0): before the first reading the engine is forgotten (`Engine::unloadForTests`) and `QB_AI_ENGINE_LOAD_MS=1500` makes its
load slow: Play must return within 0.5 s with the button disabled and saying "Checking ..." (screenshot `play-checking`), and the
reading must start by itself. STF4c: `shutdownTools()` right then waits for the engine's load thread (`Engine::prepareThreadRunning`); with
`QB_READ_ALOUD_START_MS=700` the test frees the Read Aloud models in the registry's thread after the worker looked at them, and the
reading still ends well with its three sentences.

## v0990h (0.99.0)

STF4c (0.100.0): a model deleted while the registry's work thread unloads it (`QB_AI_UNLOAD_MS=800`) waits for that unload.
`qb_v0990h_tests`: the AI engine packages against a fake libqbai (`tests/fakeqbai/FakeQbAi.cpp`, built as
`<build>/tests/fake-ai-engine/libqbai.so.1`: a sine for speech, a fixed text for recognition, a fake card from
`QBAI_FAKE_CARDS`, `QBAI_FAKE_SLOW_MS` to slow it down, files beginning with `FAIL` or `NOGPU` that do not load, and
`qbai_fake_stats`): no network and no engine until a button is pressed, the interface's versions, no engine installed, the
device choice (Automatic, fixed cards, the CPU), the engine loaded (`QB_AI_ENGINE_LIB`), its devices reported to `ModelMemory`,
the shared cores, tool interface 1.3's `aiEngine`/`aiPickDevice`/`aiDeviceChoices`/`aiPanel`/`aiModelFile`, a model registered
and unloaded, speaking at once and streamed, cancelling, a busy model kept, the 80 % rule, Automatic's fall back to the CPU,
recognition, the speed of speech, the sound output (open, write, position, pause, stop, refusal without a device); the catalog (`QB_AI_CATALOG`; the program's own), the downloads from a local "release"
(`QB_AI_MODEL_SOURCE`: a file in parts, a wrong checksum, going on after a stop, cancelling, a model too large), the engine
package from a file and from a "release" (`QB_AI_ENGINE_SOURCE`; `QB_REQUIRE_SIGNED` for the refusal of unsigned ones), the
engine the app carries (`QB_AI_ENGINE_BUNDLED`, a folder in place of the APK's `assets/full-addons`, Android 0.109.0), the
panel (screenshots `v0990h-panel-*`), the package recipes (`addons/*-engine`, with the pack and `<build>/qbai/libqbai.so.1`:
stage, package, `tools/check-engine-package.py`; the handwriting engine's clear message without its pack) and, in a child
process, the real engine when built (Sonic's speed with the pitch kept; the real sound output (miniaudio's silent backend in a container); with `QB_AI_WHISPER_MODEL` (whisper.cpp's tiny English
model) and `QB_AI_WHISPER_SAMPLE` (jfk.wav) a real transcription; `QB_AI_QWEN_TALKER`/`QB_AI_QWEN_CODEC` a word of Qwen3-TTS).
The recipe checks take the packs from `QB_AI_ENGINE_DIR` and `QB_ONNXRUNTIME_DIR` (default `build/ai-engine`,
`build/onnxruntime`). Without the pack and libqbai those parts print a line and are not counted.
## v0100e (0.100.0: the small ones)

`qb_v0100e_tests` (xvfb; needs `python3`, `sort`, `cmake` for the version checks; one window with a project): the full text of a cut-off message
(footer note, mark, save state, message line; the window's size, Copy, Close; a short message opens nothing), the mind map's wheel (alone,
with Ctrl, a touchpad's small steps, sideways), the right button (moves the map by as much as the pointer, no menu at the press or after
a move, one menu at the release, the menu key, the middle button and the selection box as before), S-I06 (a note made and being edited, then
Undo, Redo, a second note, a rebuild; the crash needs the fix out to show), the version 0.100.0 in `compareVersions`,
`Project::compareVersionText`, the Python tools (`update-feed`, `make-package` twice, `addon-entry`, `download-page`, `security-watch`),
`sort -V` and Android's versionCode formula, AU-05 (`sysinfo::projectLines`), AU-06 (`LearningStore::trim`, a full store), AU-07 (a local
server sees the request of the real update check with the system's language set to German: no `Accept-Language`), AU-09 (the same
shape in English, German, Russian and French), AU-10 (the page's two boxes). `xvfb-run -a build/tests/qb_v0100e_tests /tmp/shots`.
## v0100h (0.100.0: the official add-ons become parts of the program)

`qb_v0100h_tests`: the list of the parts against `packaging/builtin-addons.txt` and the add-on folders; the table of the nine dictionaries
(`core/Dictionaries.*`) against their folders and the program's languages; `addons::installBuiltin` from a folder of test packages (the update from
0.99.0: replaced, switched-off state and settings kept, newer left alone, once per version, "there already" and nothing twice), switching a part off
and on (`contentDirs`), no removal of a part; the Add-on Manager's two lists (`addonList`, `addonParts`), ticks and Remove; the dictionary offer with a
local HTTP server (`QB_AI_ENGINE_SOURCE`, `QB_REQUIRE_SIGNED`: No fetches nothing, an unsigned package is refused, Yes installs, removal), the address from the
release tag, File > Options > Corrections > Spelling (nine entries "not downloaded", No goes back, Yes downloads); `tools/release-notes.py` and
`tools/full-addons-size.py` on a folder of test packages, the packaging scripts' text, `make-package.py core --builtin`. Needs `python3`, nothing else.
`xvfb-run -a build/tests/qb_v0100h_tests /tmp/shots`.

## v0100f (0.100.0: the model menus, the download window, resumed downloads)

`qb_v0100f_tests` (49 checks): `core/AiModelInfo.*` (fits this computer by the 80 % rule with injected RAM figures, size on disk, the files of removed
models and the provider interface), `ui/AiModelForm.*` (every catalog model reachable through the menus, rows only where there is a choice, the "not downloaded"
marks, choosing a missing model opens the window, "All Models..."), `ui/AiModelWindow.*` (fits, Download through a local HTTP server, Remove, the leftovers),
`ui/AiDownloads.*` resume (server with Range, one answering 200, one answering 416, a file in two parts), the Options button and the Handwriting install
dialog. Needs nothing but the build (no engine, no network: the "release" is a `QTcpServer` of the test; `QB_AI_CATALOG` and `QB_AI_MODEL_SOURCE`).
`xvfb-run -a build/tests/qb_v0100f_tests /tmp/shots`. The tablet fit test has the entry `models` (`QB_FIT_ONLY=models`).

## v0100g (0.100.0: Speech Transcription 1.11, the one model, the add-on "Transcription Model")

`qb_v0100g_tests` (42 checks): the one model (catalog entry, address, size, SHA-256, no other model or address in the add-on's source), the hint of a
failed download (a closed local port), the settings of 0.99.0 switched to the one model and the old model files in the removal list, no live mode in the
tool's commands, the menus and the options, Transcribe struck through without the model and enabled with it, a transcription's progress bar and Cancel, the
add-on's model replacing large-v3-turbo and the way back, and bad model files (no model, English only, one that crashes, one that does not load, one that
hears nothing) refused without a crash. The test program answers `--check-asr-model <model> <wav>` itself (it stands in for the program in the
add-on's test transcription) with the fake engine (`QB_AI_ENGINE_LIB`); `tests/speech_test_model.h` puts the catalog model on the disk as a sparse file;
the add-on is "installed and enabled" by a folder named `transcription-model` in `QB_TOOL_DATA`. Needs the build's `tool-plugins` (the speech add-on
and `libqb-transcription-model.so`). `xvfb-run -a build/tests/qb_v0100g_tests /tmp/shots`.
STF4 (0.100.0): the program sets `QB_TIMING` at its start (the timing lines of the whole run go to its log). With the test switch
`QB_SPEECH_HEADER_MS` (a model file whose header takes that long to read: a slow drive) Transcribe must return within 0.7 s, and the run must
complete; the timing lines of that run (written to a file through `dup2` of the error output) must hold the window thread's steps of the start,
the work thread's steps of the model's load (the device setting is switched to "cpu" so that the model is loaded again), a registry call with
the window thread's share, the device list with its thread, and the run watch's line for the window thread held up 0.4 s by the test.

## v0100t (0.100.0: the audit of the rest, REST-1 to 12)

`qb_v0100t_tests`: the passphrase check (one long word, words written together, a Chinese and a Russian phrase, three words of the suggested list, what keeps its value),
the pronunciation list's cache, the mind map's lost right release / right press during a left drag / sideways swipe and Shift + wheel, the Read Aloud page's width
(minimum size, readouts inside) and presets (a moved slider, Remove asks), the sub page's sideways scroll bar, the question after the dictionary download, the marked
recent-project entries. The key store's late answers are in `v0100d` (needs `dbus-daemon`). Needs nothing else. `xvfb-run -a build/tests/qb_v0100t_tests /tmp/shots`.

## v0100p (0.100.0: the audit of Speech Transcription and Transcription Model, TRANSCRIPTION-1 to 15)

`qb_v0100p_tests`: the real `quillbinder` answers `--check-asr-model` with an installed program update on record and leaves the loader's `state.json`
untouched; the checked WAV reader (`core/WavRead.h`: 0 bits, a chunk length beyond the file, a cut-off description, 64 bit float, 24 bit stereo 48 kHz,
40 channels); the WAV writer on `/dev/full`; the manifests (`minApp` 0.100.0, no Android), the pinned address, the interface guard; at work with the
fake engine: a model that does not load leaves no text and keeps the recording (also with "delete the recording" on), a queue goes on past a recording that
cannot start, a model file replaced by another of the same size is not used, Record while a text is written says why, Cancel stops a piece of 4 seconds
at once. Needs the build's `tool-plugins`, `tests/fake-ai-engine` and the `quillbinder` program. `xvfb-run -a build/tests/qb_v0100p_tests /tmp/shots`.
Suites that install the Speech Transcription package before the program's version is 0.100.0 set `QB_TEST_APP_VERSION=0.100.0` (read by
`addons::inspect`, test builds only).

## v0990o (0.99.0: handwriting, part 2)

`qb_v0990o_tests`: the model's input (96 high, width a multiple of 8, padding, planes, see-through pictures), the codec JSON, the
greedy path (double letters, NFC), the word lists (TSV, gzip, folding, edit distance), the word layer on frames made by hand (near
miss, capitals, a name kept, a name with a comma, an umlaut, an acute, a split word, no split with a close word, the main and the
fallback language, CTC forward), the install part with no engine (status, the panel's kinds). With the real model (a folder
`QB_HW_MODELS`, else `/home/claude/work/hw-models`, with `ppocrv6-small.onnx`, its codec, `wordlist-en.tsv.gz`, `wordlist-de.tsv.gz`;
the ONNX Runtime pack of `tools/get-onnxruntime.sh`; Comic Relief, OFL, from the system's fonts) it draws 14 lines of text, clean and
blurred, tilted and noisy, and prints the characters' and the words' accuracy with and without the word layer, then umlauts, a name,
the languages' order, alternatives, boxes, the registry and the unload after 11 minutes (the registry's clock is set by hand). The
real-model checks are skipped with a message when a file is missing (63 checks run without, 83 with). `QB_HW_DEBUG=1` prints each
word's alternatives. Screenshots `hw2-lines.png` (the lines with the reading without and with the layer), `hw2-install.png`.

## v0990j (0.99.0: handwriting, part 1)

`qb_v0990j_tests`: one window with a project and a `FakeRecognizer` (a fixed text per line; `PenInput`'s clock is the test's own,
`InkCanvas::advance()` is called by hand, so nothing waits for real time except the button's long press). Synthetic
`QTabletEvent` and `QTouchEvent` sequences sent to the canvas. The defaults per system (`forceAndroid`), the plain parts (scratch
detection, `HandProtection`, `PenInput`), the button and its four looks (tap, long press, right-click, hidden by default, View >
Toolbars switch), the first use with no recognizer (File > Options > Handwriting opens, the Install slot, Russian greyed), the
three modes (the tab, the layer's mask, the pane line covered, the grid only over the pad part), writing a line in each mode, a
pen tap, the side button, finger scroll and tap, one finger writes / long press selects / two fingers scroll, the rest zone and a
tap on a button, scratching out (ink, text, strip), the fade timing (stay and fade of 400 ms), the strip (alternatives, writing
over a word, learning store, off switch, delete), Space / Backspace / Enter, Insert at the held cursor after the text moved, Pin
with check and cross (editor and synopsis), the grid styles and the size slider with its sample, the Options page, the mode
kept per device and the ModelMemory id. Screenshots `hw-*.png` of the icons, the three modes, the strip, the pin and each grid
style (`hw-grid-*.png`).

## v0990b (0.99.0)

`qb_v0990b_tests`: the AI's default cores (1->1 ... 16->12), the 50 % and 80 % rule with fake RAM and card figures
(`sysmem::setFakeRam`, `ModelMemory::reportDeviceMemory`; the clock is set by hand), the idle unload (by hand and by the timer),
the low-memory signal (injected; idle models only), the message line "Model change in progress", a tool of interface 1.3
(`tests/tool13`: registers, is asked to unload, is refused, busy models stay) and one of 1.2 (`tests/tool12`, built with the
header of 1.2), and the page File > Options > General > AI Models (default, change kept after the settings are read again,
memory line). The two test tools are loaded from `<build>/tests/tool12-plugins` and `tool13-plugins`.
STF4b (0.100.0): the idle rule's timer frees a model that takes 1.2 s in the registry's work thread (`ModelMemory::unloadThread()`)
while the window's thread pauses less than 0.4 s (a 10 ms timer, `longestPause`) and the model counts as loaded until it is free; a
load from a work thread (`requestLoadFromWorker`) waits there for the oldest model's free and is then allowed; a model in use is asked
once and the load refused; the 1.3 test tool, loading from a work thread, is asked to unload its old model outside the window's thread
(`lastUnloadInWindowThread`). The low-memory check waits for the background unload.
STF4c: two loads from work threads behind one delayed unload, together over 80 %: one allowed (pending loads count); a model used
while its unload waits stays and a later unload frees it; `shutdownTools()` during a 2 s unload ends the unload thread (the unload
finishes within 5 s).
## v0990l (0.99.0, item 122: the small interface)

`qb_v0990l_tests`: the rule (`smallui::belowFullHd/resolve/touchTargetPx`, both sides of 1920 x 1080, the three choices), the
View > Small Interface check item (off at first, no Android choices on Linux), the mode on and off in a wide (1280 x 800) and an
upright (1080 x 1920) window, with the inspector shown and hidden (pane sizes, toolbars and their places, menu bar, the saved
state, binder and inspector back in their splitters), the nine round buttons (size at least 9 mm, one row or column, inside
the window, theme colors, keyboard focus), each button's action (new document, bold, italic, style menu, labels and icons,
menu with all the menus and the way back), the binder and notes panels (a part of the width from the left or right, a sheet when
upright, one at a time, Close, Esc, the focus line after the slide), record only (grayed with the reason without the add-on; the
add-on is loaded in a second run of the same program, `--addon`, because the tools are loaded once per program), a profile that
keeps the mode (profile files, switching both ways) and the Android rule through `setSmallChoice` / `applySmallRule` with sizes.
Since AU-03 it also runs the Alt letters: Alt+Q types nothing, AltGr+Q still types "@", Alt+F opens File (full), Ctrl+Alt+S switches the mode, and in the small interface Alt+V, Alt+F and a plain Alt open the menu button's menu (screenshot `small-alt-v.png` is a grab of the screen, because a menu is a window of its own); `qb_v017_tests` checks that the eight entries of New Connected Note have eight Alt letters.
The window is resized by `resize()`; the offscreen screen keeps its size. Run: `xvfb-run -a -s "-screen 0 1920x1080x24"
./qb_v0990l_tests /tmp/shots`.
## v0990g (0.99.0: the menu walk)

`qb_v0990g_tests`: one window with a project. Navigate > Inspect names (25 characters at most), the renamed commands, the
Appearance and View names alike, the Search button's menu, no lower-case start, Format > Style with 3 more styles (at most 25
entries), the item menu without grayed Convert/Merge entries, Edit > Select gone, View > Toolbars and the bars' right-click
menu in the same groups, menu depth, the mind map's Note Style menu, an Alt letter on every command, "…" rules, Find Command
without the binder-title menus, F1 in Project Statistics. Run: `xvfb-run -a ./qb_v0990g_tests /tmp/shots`.
## v0990d (0.99.0, item 118: tables, focus line, Cancel in Compile, link contrast)

`qb_v0990d_tests`: the table keys (Down and Ctrl+Return in the last row, Up in the first row, in the middle, at the end and at
the start of a text; a cell of several lines; Undo), the focus line on each part (0.106.1, item 260: the part is known but no line is drawn; the placing line by `showPlace` in every theme) (binder, outliner, corkboard, editor,
inspector, copyholder, never two at once; its place and its 2 px color in every built-in theme, with screenshots of a light
and a dark one), the link contrast of every built-in theme x paper/background x link color (504 pairs, listed in `link-contrast.txt` in the shots folder; also with the standard olive paper), a link shown in the notes' dark paper beside the editor's light paper in "Shelin's Dark Theme" (the highlighter's per-paper color),
the note for own colors in Options > Appearance, and Compile: a project of 80 documents compiled to Word and cancelled by the
button and by Esc after five documents (the older file untouched, no temporary file, "n of N" shown, the message line), a fake
converter (`QB_PLUGIN_PATH` with a JSON definition, a script that waits and starts a helper) stopped with its helper (the
check reads `/proc/<pid>/stat`; Linux only).
## v0990f (0.99.0, item 113, part 2: the encrypted project and the encrypted backups)

`qb_v0990f_tests` (a window; needs the crypto pack; `QB_TEST_KEYSTORE=memory` and the device's key roles are set by the suite;
`gpg` on the PATH or `QB_TEST_GPG_EXTRA` for the GnuPG checks, skipped with a message otherwise): the vault (seal, unseal, plain
names, copies in and out, pictures, decrypted copies in `$XDG_RUNTIME_DIR`, a failed encryption writes nothing:
`QB_TEST_SEAL_FAILS`); a project with every kind of file encrypted by `encryptFolder`, the walk (every file OpenPGP but the
marker and the lock, none holds a word of the project), each kind read back, writes after it (texts, notes, snapshots, objects,
the shown lock), the waiting files and the journal of a save cut off at a rename and its recovery, the emergency copy, a conflict
copy and its snapshot, decryption back to the same bytes; a conversion cut off after n files both ways
(`QB_TEST_CONVERT_STOP`), opened half done and finished; a wrong passphrase, a locked key (refused, nothing written, then the key
store), a missing key (the sentence, nothing written, the window's box with Import Keys), a damaged file; backups (`.zip.gpg`
names, made with the key locked, the newest-N rule with plain ones, a cut copy, restore, locked restore, Move Old Backups, GnuPG
opening a backup and a text, an encrypted project's backup restored encrypted, a Scrivener project's); the window (the unlock
dialog with a wrong and a right passphrase, Save a Copy as Scrivener refused, `changeProjectEncryption` off and on, File >
Options > Encryption's switches, Restore asking for the passphrase); and the speed figures of the autosave with and without
encryption (the welcome project and a large project of 1000 documents; `QB_MEASURE=1` runs only these); and the review's
findings (`reviewFindings`, alone with `QB_REVIEW_ONLY=1`: Save As and Save a Copy stay encrypted, a missing public key, a stray
encrypted file after a decryption, another computer's lock, a damaged or missing marker (no opening, no backup), damaged first
bytes, the restore's leftover ZIP file, and no title in a conflict copy, an interrupted-save copy or the emergency copy). Screenshots
`v0990f-*.png`. `forgetFinding` (AU-01, alone with `QB_FORGET_ONLY=1`): Forget the passphrase with a project open keeps the key unlocked (no conflict copy, no "changed elsewhere"), an unread document is still shown, a locked key makes a read ask for the passphrase (right one: the text; Cancel: the locked-key notice, no conflict copy at the next save), and the key is locked when the last encrypted project closes.

## v0990k (0.99.0, item 113, part 3: the key wizard, the key folder, Import Keys, export, File > Options > Encryption)

`qb_v0990k_tests` (a window; needs the crypto pack, `gpg` for the key files, `QB_TEST_KEYSTORE=memory` is set by the suite): the
sync program names and the refused places, the wizard end to end with test hooks for the folder dialog and the shown
recovery passphrase (six words proposed, a weak own passphrase refused, the project, backup and sync folders refused, the
recovery passphrase shown once, the two words asked, the check, the second copy), the folder's five files, the README without a
secret, the recovery passphrase and the passphrase in no file under the test's home, Import Keys on a second device (a wrong
passphrase takes nothing, the right one once), a key file made by gpg (v4 Curve25519 taken, RSA and a non-key refused),
Export Keys, the Options page with the switches (no project, own format, Scrivener project with its reason, Apply passes the
changes, a failing switch is reported) and "Forget the passphrase". Screenshots of each wizard step and of the page. 

## v0990e (0.99.0, item 113, part 1: the OpenPGP layer)

`qb_v0990e_tests` (no window; Qt Core only): keys made, exported and imported (public only, with the secret part),
unlock (wrong passphrase, once per session, NFC), round trips of texts and files to the writer's and the recovery key
(the packets: two session keys and SEIPD v1), the size limit, damaged messages (a changed byte, cut short, noise, zeros:
`Damaged`, no text), a locked key, foreign keys made by hand (v5, v6, RSA, an unknown algorithm), the key ring on disk
(permissions, read again, damaged), passphrase change and removal, the word list and the generator (1,000 passphrases),
the strength check (weak, short and strong examples), the key store (in memory; QtKeychain in a child without D-Bus; in a
child under `dbus-run-session` with `gnome-keyring-daemon` the Secret Service round trip, skipped without them), the
suite's own libraries (`readelf -d`: nothing new) and exports (`nm -D`: no RNP/Botan names; the target has
`ENABLE_EXPORTS` like the program), and GnuPG both ways for each `gpg` on the PATH and in `QB_TEST_GPG_EXTRA` (spaces
between): GnuPG imports and decrypts Quillbinder's keys and files (AES256.CFB, MDC), Quillbinder decrypts GnuPG's files,
GnuPG's own v4 key works in Quillbinder, RSA, Ed448 (v5), NIST P-256 and, with GnuPG 2.5, its "pqc" key are refused. No
`gpg`: "SKIPPED" and those checks are left out. Needs the crypto pack (`tools/get-crypto.sh`) in the build; without it
the first check fails.

## v0950f and v0950g (0.95.0, item 102: eleven languages)

`qb_v0950f_tests`: the language list (codes, own names, the machine-translation mark in the interface's language, the
locales), the language of a first start (`QB_SYSTEM_LANGUAGE` names the system's language; a child process `--child-first`
starts with no settings, and with the settings of an earlier version), the settings keeping each language, every
`translations/quillbinder_<code>.ts` (nothing unfinished, empty or missing against the German file, placeholders kept) and
its `.qm` and Qt's `qt_<code>.qm` (the compiled texts equal the .ts), the manuals (same headings as `docs/manual.md`: count,
level, order, numbers), quick start guides and welcome projects as files and resources, the objects' Choice values (the
welcome project's values are in the program's lists in that language), plural forms, the first-start page's and Options'
drop-down lists. `qb_v0950g_tests`: each language in a child process (`--child <code>`, `QB_LANGUAGE`): the manual opens at
the section asked for by its English name, the welcome project is made, the menu places its texts and the quick start guide
name are in that language's menus, F1 in the corkboard view, one Alt letter per inspector tab entry; the nine dictionary
packages (`tools/stage-dictionary.sh` fetches them from raw.githubusercontent.com into `~/.cache/quillbinder-dictionaries`,
so the suite needs the network once; license, install, found, words checked); the speech tool's language lists; the keyboard
sets "lt" and "pl".

## v0940b (0.94.0)

`qb_v0940b_tests`: the menus' places (View > Layout, Split Editor, Format > Font, Insert links, Help > Add-ons and Updates,
Troubleshooting and Development), Find Command (filter, Return, double-click, grayed commands), the first start's page,
Help > Add to / Remove from Application Menu with a fake AppImage in a temporary HOME (move, failure, `$APPIMAGE`, the
updater's `.before-update` copy), the full AppImage's window and `quillbinder --install-folder` (with and without display,
needs `build/quillbinder`), the start script and the download page's size note.

## v0100i (0.102.0, item 199: Read Aloud's small voices)

`tests/v0100i_tests.cpp` (no window): the program's catalog entries (languages, licenses, fixed addresses, six voices each, none without a license), which
model reads (cards with 7, 3.2 and 1.5 GB free, no card, the speed test, the writer's choice, what is installed), the controls, the model through the
stand-in for libqbvoice (`tests/fakeqbvoice`, `<build>/tests/fake-voice-engine/libqbvoice.so.1`, the test switch `QB_VOICE_ENGINE_LIB`), a reading
through the Session. Real voices: `QB_V0100I_REAL_LIB` (a built libqbvoice) and `QB_V0100I_REAL_DIR` (a folder per catalog id) let every voice
of the catalog read a sentence (`tools/real-model-checks.sh`). The system-test case S-J06 (`cs_new099c.cpp`) reads with Pocket TTS chosen.

`tools/real-model-checks.sh [build] [models dir]` also runs the real-model checks of v0100c (Qwen3-TTS 1.7B) and v0990m (Whisper) with the files of the
releases (checked against `resources/ai/models.json`), and v0100s.

## v0100q (0.100.0, the audit of the Translation Helper)

`tests/v0100q_tests.py` (Python, 30 checks, offline): every `tp_*.ts` of the add-on has the same texts as `tp_de.ts` (a text that is not translated
yet is an entry with `type="unfinished"`, made by hand, never by lupdate), the two manifests agree and promise nothing the add-on does not do, and the
source of the engine holds the fixes that need CTranslate2 to run (plain text for the writer's words, a stopped batch comes back empty, the kept prompt
states are bounded). The behavior is checked by the add-on's own programs (`addons/translation-proofreading/source/tests`: `tp_logic_tests`,
`tp_helper_tests`; build with `-DTP_TEST_SWITCHES=ON`, run offscreen; they need no model): the close while a model loads (a blocking call of the worker
is answered), the order of unload and request when the model changes, a menu on an old result, Copy and Into Editor while the new result is on its way,
moving the panel during a run, the lookups in a thread of their own, a damaged dictionary file, a special token in the writer's text, the update from
1.6 (no language lists carried over) and the removal of old model folders (a question first; a link is only unlinked).

## The suites

    QB_SUITES="v040 m13" QB_SAMPLE=10 tools/run-all-tests.sh build/test-results-x11 x11   # the default run
    tools/run-all-tests.sh build/test-results-x11 x11       # the full suite, only when the user asks
    xvfb-run -a build/tests/qb_fixes_tests /tmp/shots       # one suite by hand

- `QB_SUITES` names suites as the runner prints them (`qb_tests`, `ui`, `m6` ... `m14`, `fixes`, `v017` ...).
  `QB_SAMPLE=10` adds whole suites drawn at random until about 10 % of the checks are covered (counts from
  `tests/check-counts.txt`); it prints the seed and the suites, and `QB_SEED=<n>` repeats a sample. A full X11 run
  writes `tests/check-counts.txt` anew: commit it with the job. Keep logs out of the conversation: read the runner's
  one line per suite and the FAIL lines, not whole logs.

- `qb_saveas_tests` (0.93.0, item 25: File > Save As in four ways with changes not saved, the original unchanged byte by byte, IDs, locks,
  Open Recent, later saves, the backups' fresh start, refused names, File > Export > Quillbinder Project..., the menus and the dialog).
- `qb_tests` (core, formats, compile), `qb_ui_tests`, `qb_m6_tests` ... `qb_m15_tests`
  (one per milestone; m14 printing; m15, the tutorial of 0.15 to 0.30, was removed in 0.40),
  `qb_fixes_tests` (corrections of 0.14.1), `qb_v017_tests` (0.17: icons, icon bar, fonts,
  color buttons, folder comments, mind maps, developer guide), `qb_v018_tests` (0.18: Compare and
  Transfer with Word / LibreOffice files, Mind Map Help and example board; uses LibreOffice and
  pdftoppm when installed), `qb_v019_tests` (0.19: Page Down / Page Up, crash and freeze reports,
  sessions that ended unexpectedly, saving on SIGTERM, Help > System Information and Crash Reports;
  starts `<build>/quillbinder` and ends it with signals), `qb_v020_tests` (0.20: the Objects sheet with
  templates, colors, folders and links; the data-safety fixes: control characters, unreadable text files,
  backups over 4 GiB (a sparse 4.3 GB file, about 30 s; `QB_SKIP_BIG_BACKUP=1` leaves it out), autosave
  while typing, Scrivener-format working copies, the spare copy of the project file, mind map ranges), `qb_v021_tests` (0.21:
  File > Options in Scrivener's layout and what each option does, Ctrl + wheel zoom, the inspector's zoom, mind map
  colors / shapes / icons / line menus, the Compile Overview window), `qb_v0211_tests` (0.21.1: the format bar's target,
  the editable bookmark preview and its mirror (a stress run of 400 edits; `QB_MIRROR_SEED` repeats one, `QB_MIRROR_DEBUG=1` traces),
  a zoom per part, mind map backgrounds per theme kind, places kept with the project, formatted object texts, credits), `qb_v0212_tests`
  (0.21.2: Scrivener style marks and paragraph styles, project bookmarks as Scrivener for Windows writes them, marks left in projects
  imported before 0.14 taken out when they open, the writer's standard settings put once; `QB_USER_SAMPLE=<folder.scriv>` also imports
  a real project), `qb_v040_tests` (0.40: the welcome project, the Quick Start Guide, Third-Party Licenses and About,
  "Combined Text", menu places of the guide and the welcome texts), `qb_v0401_tests`
  (0.40.1: a family per design of a font with several designs, the format buttons of a selection), `qb_v0402_tests`
  (0.40.2: no jump on a click or right-click, the look per project and the built-in themes unchanged, the border,
  the Appearance submenus of the right-click menus, project settings saved and loaded with the per-section choice,
  style changes reaching all text of the style), `qb_v0403_tests` (0.40.3: titles from the first line, No Style redefined
  from the panel, the short spelling menu, the format bar showing what is seen, dialogs above the Styles panel, the alignment
  of the main text, the chosen style list), `qb_v0601_tests` (0.60.1: Paste with Formatting, Show Invisibles, the total of a
  folder, paragraph styles over several paragraphs), `qb_v0602_tests` (0.60.2: the three ways to paste in the right-click menu),
  menu audit.
- `qb_v0604_tests` (0.60.4: the paragraph buttons of the format bar, the Wayland line of the README).
- `qb_v0605_tests` (0.60.5: a generated 500,000-word project in Scrivener format: autosave times and what it writes,
  the full save, the fingerprint, files changed in Scrivener; the right-click menu's time and size, Qt's animations off,
  the quick save when a dialog takes over). Times are printed; the limits are generous for a two-core machine.
- `qb_v061_tests` (0.61: tool interface 1.1 with a tool built for 1.0 (`tests/tool10`, the old header), Undo/Redo in the
  standard toolbar, the add-on Speech Transcription: models, headers, languages, pieces, files, the package, the button and
  its menu, the inspector tab, the options, downloads from a local test server, Vulkan through Mesa's lavapipe
  (`GGML_VK_VISIBLE_DEVICES=0`), recordings from a WAV file and a PulseAudio pipe source). Needs `tools/get-whisper.sh` and
  the add-on package; `QB_SPEECH_FAKE=1` writes "Piece n" instead of running a model; `QB_SPEECH_MODEL_FILE=<ggml model>`
  adds checks with real recognition; `QB_SPEECH_OFFICIAL=small` downloads that model from Hugging Face through the add-on
  (allowed in the cloud session since 2026-11-08: `huggingface.co` and its download host `us.aws.cdn.hf.co`);
  `QB_SPEECH_EXTRA="<wav>=<word>|<word>;..."` (with `QB_SPEECH_HINT`) adds recordings that must hold one of the words.
- `qb_v064_tests` (0.64: the spelling menu at every place of words with apostrophes, the autosave while typing on
  (a gap after 5 s, at most 30 s; about 45 s of typing), the card size kept when settings are read again, the lock with
  device and renewal, a lock taken over while open, conflicts kept as snapshot and copy (texts, the project file,
  Scrivener format), opening and closing without a change writes nothing (also a .scriv), texts not arrived yet).
  The speech add-on's Record only and Transcribe / Transcribe All are checked in `qb_v061_tests`.
- `qb_v0641_tests` (0.64.1, the fixes of the system test's first run: Markdown table cells with empty paragraphs and
  tables inside cells, Split at Selection next to and inside tables, a text only shown not written over a newer one,
  nothing replaced when the other version cannot be kept (text, notes, project file), a figure cut and pasted, compile
  progress with the event loop running, cells not justified, Merge with notes, Merge Cells / Undo / Redo / Delete Rows,
  typing in a 1,000-row table against a plain `QTextEdit`; `QB_V0641_ONLY_TYPING=1` runs only that, `QB_V0641_KEYS=<n>`).
- `qb_v0642_tests` (0.64.2, the fixes of the system test's full run of 0.64.1: word counts, a picture's format on
  letters and pasted pictures, italic from RTF face names, German quotes, Markdown paragraphs (leading spaces, the style
  Centered, a bold run ending in a space), the spare copy, project and .scriv folders that are gone, a .scriv as
  Scrivener writes it opened and closed unchanged, pictures in notes, outside changes while open, Scrivener's XML lock,
  linked notes over several formats, H2O by subscript, stale menu entries, the Documents menu, `showIfOpen`).
- `qb_v0650_tests` (0.65.0, the fixes of the external audit of 2026-11-10: safe copies, the save journal and its recovery
  (also a journal naming files outside the project), contents-by-title.txt, pictures that cannot be written, partial reads,
  Roll Back (core and inspector), incomplete backups, Duplicate, object pictures, storage conversion, same size and time,
  a 70 MB archive, command exporters (exit status, event loop), bundles and signatures (RFC 8032 vector, the release key,
  test keys made with openssl, `QB_TEST_SIGNING_KEY`, `QB_REQUIRE_SIGNED`), the scratch pad, the close question, the end by a
  signal, the lock, Scrivener format with a document and a picture changed elsewhere, the manual). Needs
  `<build>/addons-dist/tool-scratch-pad.qbpkg`, python3 and openssl.
- `qb_v0700_tests` (0.70.0 beta, the fixes of the two external audits of 2026-11-10 (report A: 31 faults, report B: 14
  items) and the writer's decisions: Markdown round trips of touching formats (4,000 random sentences), the RTF
  reader's lists, damaged RTF and other encodings read-only, control characters told, the save state and the
  failed-save notice, mind maps that cannot be saved or read, backups per project, Restore, backup progress and
  Cancel, pictures in Merge and Split, questions with a default (a source check), project settings only safer,
  the 30 s latest save, the project file of a folder with several, binder depth, duplicate ids, foreign XML,
  counts, boards, Word 97 damaged copies (needs `plugins/importers/qb_doc_dump`), reading speed, the release
  workflow's jobs, `make-package.py sign`, `launcher::coreOrigin`, the self-test, German, the dark page).
  `QB_V0700_ONLY=markdown,rtf,damaged,saves,backups,pictures,dialogs,hostile,release,german` runs parts.
- `qb_v0810_tests` (0.81.0 beta, the fixes of the audit of 0.80.0: backups after a title change, restore of any size
  (a sparse 2.3 GB file, `QB_SKIP_BIG_BACKUP=1` leaves it out; 70,000 entries), onto a full disk (child runs with
  `qbfaultshim`), linked folders, snapshot titles, unchecked saves, Empty Trash, spare copies, storage conversion, the
  ui file's name, opening with old counts on a full disk, readable explanations, the failed-save notice, First Start,
  the missed backup of a signal, the release gate; `QB_V0810_ONLY=backups,saving,window,release` runs parts).
- `qb_v0811_tests` (0.81.1 beta, the fixes of the audit of 0.81.0, part 1, the four findings at function level: a damaged
  text and Roll Back (core and inspector, the damaged file kept), Merge and Split refused, Project Replace and a style
  change leaving it out, a change kept aside, a text not arrived; pictures in notes written once; a save journal that
  cannot be read and another computer's journal (young, then old); the auditor's RTF file in a child run with a time
  limit; Roll Back shows the text at once).
- `qb_v0812_tests` (0.81.2 beta, keywords, custom metadata and collections in Scrivener format: a hand-made project in
  Scrivener 3 for Windows' form read (ids, values, collections, inline notes kept as text), opened and saved unchanged,
  changed and written (forms, ids, order), saved again unchanged, read again after changes elsewhere (made here kept,
  deleted there not brought back), a working copy of an older version joined once; a Quillbinder project switched to
  Scrivener format; the inspector's values. `QB_SCRIV_REAL=<folder.scriv>` adds checks on a copy of a real project
  (never named in the repository); `QB_V0812_KEEP=<file>` keeps the project file written in that run).
- `qb_v0813_tests` (0.81.3 beta, Scrivener compatibility part 2: a hand-made Windows-form project with styles.xml, Ps/Cs
  marks, an inline footnote, a picture in Scrivener's `\shppict` form, a picture with notes, a saved .mht; read, saved
  unchanged, the marks written in Scrivener's placement, a style made here added once, content.styles removed with the
  last style; web archives packed, unpacked (quoted-printable, windows-1252, Content-ID, a hostile archive); the page view
  and its two buttons (`links::setOpenerForTests`, the copy in the Downloads folder); a Quillbinder project switched to
  Scrivener format (inline notes, notes of media, its web page as .mht) and read back; the repair of 0.81.1's stand-ins.
  `QB_SCRIV_REAL=<folder.scriv>` opens and saves a copy unchanged (every file), writes every text anew and compares what
  reads back; `QB_V0813_DUMP=<dir>` writes the texts that differ and the written copy).
- `qb_v0900_tests` (0.90.0 beta, Scrivener compatibility part 3: list items with a style in Markdown and RTF; a hand-made
  Windows-form project `Quay.scriv` (lists, links, face-named fonts, comments, footnotes, bookmarks, targets, the deadline,
  the writing history, compile.xml, ui-common.xml, a saved search, a card picture): read, saved unchanged, every text
  written anew; changes made here (freeform corkboard, bookmarks, targets, history, saved searches, card picture, compile
  author) written and read back; the project file in English and German. `QB_SCRIV_REAL=<folder.scriv>` adds a real
  project (counts only of what it holds; never named); `QB_V0900_KEEP=<file>`).
- `qb_v0901_tests` (0.90.1 beta: menus opened 30 times keep no old submenus; File > Options: every option control
  marked with its place (P/A badge, tool tip; also in "This project" scope), the pages scroll; the keyboard back in the
  text after Options, Project Targets, Take Snapshot, Project Settings, Compile; dialogs fitted to a 1366 x 768 screen;
  placeholder contrast (light and dark); Compile's Formats column also at scale 2 (a child run with `QT_SCALE_FACTOR=2`);
  Undo names and lists; the binder's empty space; Close in Find by Formatting and Print Preview; the busy pointer of
  Project Statistics; the new shortcuts and no shortcut given twice; digit grouping; the link question of a long name).
- `qb_v0902_tests` (0.90.2 beta: an arranged main toolbar gets the theme list once (and not again when taken away); the
  download page's other downloads (Linux and Windows names); Appearance without "Page View", the color around the pages
  in Main Editor, the invisibles' color in Textual Marks; the Mind Map page's color buttons beside their labels; the
  invisibles' default and an own color in the project's look (red pixels); the theme list: placed between Redo and the
  search button, Bright / Dark / Both, the kept filter, a theme chosen there and one chosen in Window > Themes).
- `qb_v0903_tests` (0.90.3 beta: backups and sync programs: `backup::isOwnBackupName`; nine copies of a backup in the
  folder push no real backup out; what a watcher of the backup folder sees during a backup (inotify: one `movedTo`, or
  `create` + `written` for the copy of two drives, `QB_TEST_BACKUP_COPY=1`; a real second drive is `/dev/shm`); a backup
  that waits for its folder and is put in place later, a cut-off copy replaced, a same-named whole backup kept; Cancel;
  old `.part` files of the work folder; a full drive under the backup folder and under the work folder (child runs with
  `qbfaultshim`); the window's messages).
- `qb_v0913_tests` (0.91.3 beta: add-on keys; keys and certificates made with openssl and `make-package.py certify`,
  packages signed with both keys as the release workflow does; add-on key trusted for add-ons, refused for a program
  update (inspect, install, launcher), changed certificates, `make-package.py verify`, the install window's note, the
  workflow's signing job; `tools/addon-entry.py` and the workflow "Official add-on"; see "Add-on keys" in
  `saving-and-safety.md`).
- `qb_v0930e_tests` (0.93.0 beta, fifth suite, items 11, 17, 18, 30: the save text, the short messages, the link, the
  fading note in the first editor's footer bar (also the corkboard's), two editors, a narrow place (mark and tooltip), a
  long message shortened, no status bar row and the window's height; the label of `APP_VERSION_LABEL` in the manual,
  the Quick Start (as shown) and the README; `docs/design-decisions.md` (ten entries, entry 2, links, comments in the
  code); Help > Report a Problem; the README's picture. `QB_README_SHOT=<file.png>` makes that picture of the welcome
  project instead of running the checks.)
- `qb_v0930f_tests` (0.93.0 beta, fourth suite, item 39: a project of 150 documents shown one after another holds at most
  16 laid out (`DocumentStore::loadedCount`); a document shown again has its text, bold text and cursor place; unsaved text
  and unsaved notes are not unloaded and the undo history of the typing works; search, plain texts and word counts cover
  every document; a `DocumentStore::Hold` keeps all, also while the timer runs; without the window's probe nothing is
  unloaded. `QB_MEASURE=1` (`QB_MEASURE_DOCS`) prints the memory of 500 documents instead of checking; one screenshot).
- `qb_v0930c_tests` (0.93.0 beta, third suite, item 38: the restore list with backups that wait in the work folder (a
  screenshot of the list), the command Move Old Backups Into the Backup Folder (its question and report as screenshots,
  never overwriting, the folder removed when empty, the action off without a project and when nothing is left), the
  temporary names (QSaveFile leftovers at the opening, the Word writer's `.part`, the speech `.txt.part`); the sources
  of the speech add-on's logic are compiled into the suite).
- `qb_v0930b_tests` (0.93.0 beta, second suite: fixes in shared code. Exports of options and themes that keep the old file
  when a write fails (`QB_TEST_WRITE_FAILS`; the options go through a temporary file, since QSettings would mix an old
  file's entries with the new). Item 16: the picture rule of the Web Page Import (the plugin's sources are compiled into the
  suite; `QB_TEST_WEB_PUBLIC` names "host:port" entries that count as public, as every test server is on this computer),
  the 400 MB limit of install, a crafted archive whose sizes overflow, the 64 KiB request line. Item 26: the main window
  listens to no application signal while its own widgets are deleted (a probe child counts the focus signal's receivers
  then; without the fix the suite counts two and ends in a segmentation fault).)
- `qb_v0930_tests` (0.93.0 beta: the emergency copy whole or said to be incomplete ("n of m", names, README), made for a
  change of the binder or the objects alone, never into an existing folder, the end by a signal and its notice, the
  messages (screenshots);
  a folder's sync answered with EIO or ENOTSUP in a child run (`--child-save`, the fault library's `dirsync` modes), an
  unreadable journal that cannot be set aside;
  the backup note after a failed opening backup, a backup that cannot be deleted (`QB_TEST_FAIL_REMOVE`), the three forms
  of a restore. Uses `QB_TEST_WRITE_FAILS`, which also works for `safesave::writeFile` since 0.93.0.)
- `qb_v0920_tests` (0.92.0 beta: files whose time alone changed and the pattern of a sync program that touches
  every file, the notice's button, the project ID in backup names and the IDs of copies, copies that fail
  (`QB_TEST_FAIL_COPY`), states that cannot be written (`QB_TEST_FAIL_STATE`, `QB_TEST_FAIL_RENAME`), the kind of a
  failed save in the German interface (`QB_TEST_WRITE_FAILS`; the suite links `translations.qrc`), the fixed mind
  map, the shown lock (`QB_WORK_MARKS_MS`, a second device through `QB_DEVICE_NAME`), the check for updates with
  a small server inside the test (`QB_TEST_UPDATE_URL`, `QB_TEST_UPDATE_NOW`, `QB_TEST_UPDATE_RETRY_MS`,
  `QB_TEST_APPIMAGE`, `QB_TEST_NO_RESTART`; a key made with openssl in `QB_TEST_SIGNING_KEY`), `tools/update-feed.py`,
  and the translator add-on's place. Needs python3 and openssl; links Qt Network. The unreachable case waits for
  two tries and a fading note, so the suite takes about 50 s.)
- `models5` also checks the designed voices (0.99.0): the voices job of the workflow, the voice-design pins, the clip check on made-up WAV files, `make-catalog.py voices`, a whole `design-voices.py make` with a fake tool (one bad clip designed again, a clip bad twice fails the run), and one check that **fails while a voice pack's size or SHA-256 is a placeholder** in `resources/ai/models.json`. `v0990n` (Read Aloud) has the voice-pack checks (a folder per language, the flat fallback, bad zips refused, the default language), `v0990h` the download of a pack after a Qwen model and its removal.
- `models8` (0.110.0, `tests/models8_tests.py`, Python only, no build): the release models-8, the project's copy of Hy-MT3 7B small: the pins against
  the Translation Helper's catalog (before and after the switch to the copy), `copy-model.py` with a made-up file, the workflow's rights.
- `models6` (0.100.0, `tests/models6_tests.py`, Python only, no build): the release models-6: the workflow's structure (42 jobs, 20 at a time, write permission only in `publish`, pins, the whisper model's size and SHA-256), the 5 x 5 step wordings, the presets as points of the grid, the seed and best-try logic and a whole `style-clips.py make` with fake tools (a silent clip made again, three failed tries use the best one, a clip no try made is counted, no middle clip stops the run), the pack and its index, the summary, `make-catalog.py styles` / `styles-json`, the style entries of `resources/ai/models.json`, and that `style-clips.cpp` compiles when the engine headers are in the tree.
- `models5` (0.99.0, `tests/models5_tests.py`, Python only, no build): the release models-5: the definitions, the program's built-in
  catalog and the workflow agree (ids, kinds, engines, files, license fields), languages (Read Aloud has none of id, tr, pl, nl;
  Handwriting none of ru; the ten word lists), the licensed voices (never juergen), the pins, the workflow's rights (write only
  in `publish`, catalog.json last, no --clobber, pinned actions, the stub job `voices`), the scripts' small parts (word filter,
  the codec's decoding) and a made-up run of the catalog step with a pin that does not hold.
- `relgate` (Android 0.109.1, items 386 and 403, `tests/release_gate_tests.py`, Python only, no build): the release's
  gate (`tools/release-gate.py`) on a made-up git history: a full run with no failure, or with its failed cases passed
  again alone on the same software (2026-12-23: tests and notes may differ, see the first section), opens it; changed software,
  a missing case, a missing tablet or a run of another kind keeps it shut; and the workflows' use of the ci/ branches (no
  untested input, the APK as a file of the run).
- `androidcode` (Android 0.114.0, `tests/android_code_tests.py`, Python only, no build): the source has no `dynamic_cast` across a
  plug-in's border, which finds nothing on Android and works everywhere else (`android.md`). Run it after every take-over from Linux.
- `packpins` (Android 0.109.1, items 206, 207, 215 and 220, `tests/pack_pins_tests.py`, Python only, no build): the
  ready-made packs' pins in `android.yml` and `android-system-test.yml` against their recipes
  (`packaging/android/android-deps-pack.sh`, with a made-up NDK), so a pack from before a change is not used.
- `dlpage` (Android 0.109.1, item 371, `tests/download_page_tests.py`, Python only, no build): the official add-ons on
  the shared add-ons page name the systems with a package on the add-on's published releases, and Android where the app
  carries it; the command line's `--addon` and the release's page job that passes the releases.
- `secwatch` (2026-11-21, `tests/security_watch_tests.py`, Python only, no build): the security watch
  (`tools/security-watch.py`) offline: versions and ranges, the CVE records' ratings and versions, Qt's list,
  GitHub's advisories, whole runs against made-up sources (what is reported, one issue per project, comments,
  failed sources, a part pinned by a commit), the watch list's versions against the build's files, and the workflow's rights.
  Since Android 0.109.1 (item 401) also the workflows' GitHub actions (ecosystem GitHub Actions): each pinned to a commit
  with its version, the list equal to the workflows' actions, a canary.
- `deps` (0.93.0, `tests/deps_packs_tests.py`, Python only, no build; since S0 also the workflows of every push, see
  the section at the top): the dependency packs of the Linux build
  (`tools/deps-pack.sh`): the six recipes (0.99.0: crypto, onnxruntime, aiengine) and the texts of their pre-releases (what is inside, license, source), the
  workflow's matrix, push filter and rights, the translator pack's license files against the add-on's
  `make-addon.sh`, and a pack made and fetched through a made-up `gh` (SHA-256 checked, paths made new).
  The three packs of 0.99.0 are made from made-up prefixes; the ONNX Runtime one is fetched back (a pack without any `.pc` or
  `.cmake` file, which `place` once failed on silently), and `get-onnxruntime.sh` refuses an unpinned download.
  `tools/check-crypto.sh` (not a suite: it needs the built pack) is the real check of the crypto pack.
  `secwatch` also checks `tools/verify-ffmpeg-source.sh` with keys made for the check (needs gpg).
- `qb_v0931_tests` (0.93.1: the rule that maps the generic font names "monospace", "serif", "sans-serif" on a platform
  that does not know them, with Android-like and Linux-like inputs, and that Linux maps none; the plain texts kept for
  search and counts stay within `DocumentStore::setPlainCacheBudget`, every text is right kept or not, a changed text
  frees its room; Help > System Information names each screen's usable area, the input devices by kind with printable
  names and the on-screen keyboard's state; screenshot `system-information.png`).
- `addonentry` (0.93.1, `tests/addon_entry_tests.py`, Python only, no build): the official entries' `folder` (a
  made-up repository with the add-on in a subfolder: commands, cache paths and keys, the source archive of that folder
  only, a Windows block's own folder, folders outside refused, no folder as before); the real entry of Translation and
  Proofreading against the add-on's manifest and folder (1.3, every script its commands name, models-3 last); the
  add-on's own `make-package.py` naming the program's runtime for Linux and Android.
- `v0990c` (0.99.0, item 116: toolbar sizes): the default (Normal; Large for Android through the function), the names and
  font factors; the choices in View > Toolbars (place, one group), the bars' right-click menu and Customize Toolbars; at each of
  Small, Normal and Large every bar, every button on a bar and every box has the size and font, and the bars of a row have one
  height (screenshots `size-*.png`); Reset in Customize Toolbars; the size kept across a restart; a profile switch applies it.
- `verlines` (0.93.0, `tests/version_lines_tests.py`, Python only, no build): the version line per system in
  `CMakeLists.txt` (`APP_VERSION` for Linux, `APP_VERSION_WINDOWS`, `APP_VERSION_ANDROID`: the same first two numbers,
  the build's pick and its stop on a wrong number), the shell lines of the scripts and workflows that read them,
  `tools/update-feed.py`, `tools/release-notes.py --whats-new [--system]` and `tools/download-page.py` on a copy whose
  Windows and Android lines have other last numbers, and the version jobs of the two release workflows. 0.99.0: the label
  per system (`APP_VERSION_LABEL`, `_WINDOWS`, `_ANDROID`) and a dry run with version 1.0.0 and empty labels: the tag,
  the title, the AppImage, full AppImage and update names, the shown version, the release text, the update file and the
  download page (also the number of every tag form).
- `qb_v0911_tests` (0.91.1 beta: toolbars rearranged freely by their grips, the row that got stuck; see "Toolbars
  rearranged freely").
- `qb_v0910_tests` (0.91.0 beta: backups straight in the backup folder, the seven toolbars and the icon bar; see
  "Backups in one folder, eight toolbars, theme buttons").
- `qb_audit1_tests` (0.64.1, the fixes of the external audit of 2026-11-09: ids of a project file and names in archives
  (`core/PathSafety.*`), damaged ZIP entries, a Word 97 file with a looping sector chain (compiles the plugin's `Cfb.cpp`),
  XML nested 20,000 deep, the keys a project may hold and the question of Load Options, the code warning of packages,
  links (`ui/LinkOpen.*`, also in imported web pages), the socket folder, Scrivener's lock before every write and a .scriv
  file whose other version cannot be kept, the computer's name; `QB_RELEASE_BINARY=<files>` (':'-separated) searches a
  release build for the test switches' names).
- `qb_v0611_tests` (0.61.1: the quote rules, Convert Quotes from File > Options > Corrections with every place and the
  scope, Project > Delete Old Snapshots with its question, Scrivener format: deleted snapshots leave the .scriv).
- `qb_v062_tests` (0.62: settings per project: the first start window, File > Options with "Settings for", what goes
  where (also changes made outside the window), Use Program Settings, the switch "which settings come first" and the look
  following it, the Options section of project settings files; tables and pictures: designs, the Markdown and RTF forms
  and RTF of other programs, the editor's table and picture commands in both storage formats, Scrivener format, the
  needed version 0.62.0, compile to PDF, Word, e-book and Markdown; LibreOffice opens the Word file when installed,
  `QB_SKIP_SOFFICE=1` leaves that out). The runner sets `QB_SKIP_FIRST_START=1` for all other suites.
- `qb_w2_tests` (Windows port W2, on Linux: the packages' platform field, the process check, pruning reports with
  their memory dumps; no window).
- `qb_v0603_tests` (0.60.3: folder totals in the binder and the footers, Inspector Background, the color of the toolbars,
  font names that are not families, double-click beside the text reveals the document).
- Printing checks print into PDF files (Print to File) and read them with poppler-utils.
- The add-on Media Playback needs FFmpeg: `tools/get-ffmpeg.sh` once (a few seconds from the pinned pack, 5 to 10
  minutes from source without one), then the test runner builds the add-ons.
- Scrivener format: `tests/scrivener_checks.cpp` reads a real Scrivener 3 project when
  `QB_SCRIV_SAMPLE=<folder.scriv>` is set (a public sample: GitHub
  writerslogic/scrivener-mcp, tests/sample-project.scriv, pinned to commit d4d42c3 of 2026-11-08 by a hash over its
  files, `kTreeSha256`; since 2026-10-31 it has no docs.checksum, which the program writes only when a .scriv has one).
- Offscreen runs have no window manager: a widget has focus only after
  `activateWindow()`; modal dialogs are answered with `QTimer` + `activeModalWidget()`.
- Never run `pkill -f` / `pgrep -f` with a pattern that also appears in your own
  command line: it kills the shell that runs it.

## The Translation Helper's own suites (add-on 2.0, 0.100.0)

The add-on is a project of its own (`addons/translation-proofreading/source`), so its suites are not in `run-all-tests.sh`: the
release workflow (`official-addons/translation-proofreading.json`) runs `ctest` there (logic, helper, plugin, exports, the dictionary
tool and, with `TP_REAL_MODEL`, real). Build it by hand against the pack of `tools/get-translator-deps.sh`:
`cmake -S addons/translation-proofreading/source -B <dir> -G Ninja -DTP_TEST_SWITCHES=ON -DTP_DEPS_DIR=build/translator-deps/install`,
then `QT_QPA_PLATFORM=offscreen ctest` in `<dir>`. 2.0 replaced `tp_ui_tests`, `tp_word_tests` and `tp_lang_tests` by `tp_helper_tests`
(40 checks, a stand-in engine with the real locking and stand-in model files, `tests/LockingEngine.h`, `tests/FakeHost.h` with
`version` 130 for the registry path) and added `tp_real_tests` (the real engine with a real model: set `TP_REAL_MODEL` to the folder of
the Qwen3 1.7B files; skipped without it; it prints `MEASURE`, `PROOF` and `TRANSLATE` lines).

## v0100k (0.100.0, item 148: the Translation Helper 2.0 in the program's tree)

`qb_v0100k_tests` (no window): what the program's tree must say about the rebuilt add-on: the manifest (version 2.0 in both copies),
the catalog (only Qwen3 and the dictionaries), the files of the add-on's suites, the removal of the three old check programs, the
fixed locking of the engine (a model's own lock), the single command, the docs, and that the add-on's sources hold no text of a person.

## ls2 (0.99.0, Live Sync discovery)

`qb_ls2_tests` (no display; `tests/ls2_tests.cpp`): the multicast DNS writer and strict reader (round trip, every cut-short packet,
self and forward pointers, a pointer chain over 8, labels and names over their limits, 64 records, data past a record, a bad A, TXT
or SRV, error codes, 40,000 mutated and 20,000 random packets), the manual address parser, the browser and responder over a stand-in
bus (found, changed, goodbye, expiry with a fake clock, query rate, own id, loopback/multicast/any/broadcast addresses, port 0,
version, another host in SRV, the 256-peer limit and the expiry of half entries), the multicast lock's holders, and **real UDP
multicast on the loopback interface** (`UdpOptions::onlyLoopback`, a port derived from the process id so that a parallel run does not
meet it; the checks print SKIP with the reason where multicast is impossible). The reader lowercases names (DNS is case-blind), so
an upper-case id is the same id. Without the pointer rule the suite hangs, which the runner counts as failed.

## v0100b (0.100.0: Live Sync faults, part b)

`qb_v0100b_tests` (no display; about 10 s, most of it signing 900 chain steps; skipped without the Botan TLS pack). The chain's checkpoint
(shortening, verification against a whole, a shorter or a missing trusted chain, forged and misplaced checkpoints, the limit), the pairing's
chosen names and discovery keys (kept in the file, none after "They Differ"), the hourly announced id and how a paired device matches it,
the service socket's folder and rights, the snapshot titles. The windows' texts (S-F01) and the real programs' behavior (S-F03) are checked by
the system test's cases.

## v0100u (0.100.0: Live Sync without compatibility to 0.99.x)

`qb_v0100u_tests` (no display; seconds; the TLS part is skipped without the Botan TLS pack). The versions of the three parts of the protocol, a session message of
version 1 refused, a fake peer that sends the HELLO of 0.99.x (switch `QB_LS_HELLO_V`) refused by both sides with `PROTOCOL_VERSION`, a `peers.json` of 0.99.x read as
legacy (kept, not trusted, not announced, the mark kept when the file is saved, pairing again makes a normal record). The checkpoint's "join again" is checked in `ls6`;
the old `ls2` and `v0100b` checks follow the new version.

LIVESYNC-11 and -5 (0.100.0): a device with two pairings (keys of each, one announced id per peer, the ids differ and change by the hour, the peer finds only its own, after one is
removed the other still finds the device and the removed one finds none of the next 30 hours' ids, the other's `peers.json` is unchanged, a record with one key is legacy);
then over real TLS: a client that never knocks, and one with a wrong secret or a pairing request with the window closed, get `NOT_PAIRED` and learn no key, pin or id; the
certificate it saw is not the device's, holds neither its key nor its pin, and is another on each connection; a paired device reaches Ready and learns the key inside; a forged
proof is `IDENTITY_MISMATCH`; the secret of a pairing does not let another key in; pairing over TLS with the window open and closed.

## v0100n (0.100.0: Live Sync, the third audit)

`qb_v0100n_tests` (no display; seconds; the forged-checkpoint part is skipped without the Botan TLS pack, the wallet part without the wallet). A
checkpoint that names another host or base state than the trusted step, or is not signed by a member, is refused (LIVESYNC-4); the service's
socket without `XDG_RUNTIME_DIR` is in a private folder of the user's own, a link in that place is refused, the old place (0.99.0) is known
(LIVESYNC-3, 15); the recovery drafts are counted without reading them, a damaged one included (LIVESYNC-14); the partial files of a transfer
and the removal of stale ones (LIVESYNC-1); the wallet's body without Qt's JSON: names with quotes, slashes and non-ASCII letters and secrets
of every length come back, and no core file is written while it is unlocked (LIVESYNC-7). The suite sets `XDG_RUNTIME_DIR`, `XDG_CACHE_HOME` and
`HOME` for itself and gives them back.

## v0100r (0.100.0, audit fixes: the parts of the program, the dictionary downloads)

`qb_v0100r_tests` (a window; packages made with `tools/make-package.py`; a local HTTP server that answers with more than a dictionary's size; `QB_REQUIRE_SIGNED` for the refusal of an unsigned package with a part's id): BUILTIN-11 and -1 (the set of the running version in either direction, the AppImage's pre-run fills in only, a newer folder follows another one, minApp at load), BUILTIN-10 (refusal, "replaces a part" note, a copy without the mark is no part and never keeps the real part out), BUILTIN-3 (only parts, named by their id), BUILTIN-4 (damaged file, Repair Parts, a failing part tried at the next start and then left), BUILTIN-12 (packed copies), BUILTIN-8 (the notice), BUILTIN-7 and -6 (switched-off dictionary, size limit with and without a Content-Length). The lock (BUILTIN-9) and the signed-list check of an update's folder (BUILTIN-3) need a real program update and are not run here; BUILTIN-5 was fixed by MODELS-6. `xvfb-run -a build/tests/qb_v0100r_tests /tmp/shots`.

## v0104a (0.104.0: the spelling language, battery and energy-saving mode, Uninstall, the bottom row, profiles, the service's start)

`qb_v0104a_tests` (a window; seconds; a folder of its own as the home folder, XDG's folders inside it): the spelling language of a first start
(228); the source of power from folders in the form of /sys/class/power_supply, the battery warning (a loaded model on battery, unplugged
while a model is loaded, once each time), the energy-saving mode (the processor whatever the choice, Read Aloud's small voice, the end when
plugged in) through `QB_TEST_POWER` (233); Help > Uninstall's plan, its window and its run in the test's folders, the AppImage given by
`QB_TEST_APPIMAGE` (235); (until 0.114 also the Legal Notice and the official server's refusal, 236); the inspector's
bottom row under Shelin's Dark Theme and no Zoom list (230, 231); the built-in profile's toolbars and a version-1 profile file (234); the
service's start through the program file and the loader, which does not count it as a start of an update (232); a superscript space before a
comment through the Markdown form (Windows 0.104.0, the system test's S-E04: the letters and the comment keep superscript, the space comes
back plain by design).
Elsewhere: `v0100j` (229, the closed project in the Options window), `v0990b` (220, the cores), `sync_server_tests.py` (236's server script).

## v0103a (0.103.0: the saved secrets' place, the wait for the key store, the options' window)

`qb_v0103a_tests` (a window; seconds): what a PIN must be; the first question; moving the secrets under a PIN and back (canceled, a wrong PIN, a
damaged file, a store that takes only a part of them, nothing in plain in any file of the program's folders); the PIN's windows (two callers at
once, Cancel, Forgot PIN); the note of the wait for the key store is no window; the options' row of points and the scroll bars (items 209, 210).
The PIN's parts are skipped in a build without the wallet. Elsewhere: `ls5` part `asking` (Ask to Join over real links), `ls7` (its windows),
`v0100s` (the speed test and the readings, the voices' order), `v0990n` (the device changed while a model is loaded).

## v0108b (0.109.0, the audit of 2026-12-18)

- `qb_v0108b_tests`: Import > Files in a worker thread with Cancel (374; `QB_TEST_IMPORT_DELAY_MS` makes a file slow), the
  auto-map's kept notes and its Undo (375), the binder's Undo (376), the backup ID of a copied folder (377), the Combined Text
  note (378), the settings search and Find Command's row for it (379), the open document in the layout file (380), Uninstall's
  own files (381), the First Start window (390) and the empty format bar (391). `QB_TEST_SIGNING_TODAY` (yyyy-mm-dd) stands in
  for today in the certificate checks of v0913 (396).

## Waiting for a state, not for a time (0.109.0, item 405)

A check that looks at something that comes a moment later (a window's text, a row's state, a call that a fake answers) waits for
it with `QTest::qWaitFor([&] { return <the checked state>; }, 5000)` instead of a fixed `QTest::qWait(n)`: it goes on as soon as
the state is there, and a slow machine gets up to 5 s. A fixed wait stays where the check is that something does *not* happen
within a time (nothing unloaded while a job holds documents) or where a file's time must move on. A check of files compares
the files it is about (v0930f: the documents, not this computer's layout file, which the automatic save writes since item 380).

