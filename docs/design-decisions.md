# Design decisions

Some properties of Quillbinder look like faults to a reader who does not know why they are there: a warning that does not
block, a save that counts although the drive did not confirm it, a file that is not encrypted. This document records the
reasons behind such deliberate choices, so that an audit or a new contributor can tell a decision from an oversight.

Each entry says **what** the program does, **why**, what it **costs**, and **what would change** the decision. The reasons
carry a mark:

- **[recorded]**: the reason stands in the code, the manual or the developer notes (the place is named);
- **[reasoning]**: an argument, not measured.

An entry can be wrong or out of date; where the code has moved on, the code wins and this text is to be corrected.
The state described is that of version 0.93.0.

## 1. One writer at a time: the lock warns, the save protects

**What.** While a project is open, a lock file in it names the computer. Opening the project elsewhere shows who has it, with **Cancel** as the default and **Open Anyway** beside it; a lock that was not renewed for 15 minutes counts as left over (`MainWindowSync.cpp`, `confirmLock`). Every save compares the files' content with what was read: a document changed elsewhere and here is kept in both versions (a snapshot and a copy in *settings/conflicts*), and if the other version cannot be kept, nothing is saved over it (manual, "Where your work lives"). Each project has one save journal with a fixed name, and a file that is being written waits beside its target under the target's name with a fixed ending (`SaveBatch.cpp`).

**Why.**
- A lock that travels through a sync folder arrives late, and a computer that crashed or was switched off leaves its lock behind with nobody to remove it. A lock that could not be overridden would shut writers out of their own work. So the lock informs, and the writer decides. [reasoning]
- Because the lock cannot be relied on, the protection sits where it can be enforced: at the moment of writing, by comparing content and keeping the other version. [recorded: manual]
- The journal has one name on purpose. A second computer's save finds the first one's journal under that name and waits (up to 15 minutes) instead of writing over the files of a save in progress. With a name per save, the two saves would not see each other. [recorded: `Project::finishInterruptedSave`, comment of 0.81.1]
- A waiting file that carries its target's name can be told to its document after a crash, also when the save had one file and so no journal. [recorded: `SaveBatch.h`]

**Cost.** Two programs that write the same document of one project at the same moment, after Open Anyway, can still collide before the file is put in place. Since 0.93.0 a waiting file of another save that is in the way is moved aside into *settings/conflicts* and told, never written over, and a journal that cannot be read and cannot be set aside is not written over either (the save waits and says so); the gap that remains is two saves staging the same file in the same instant. This was not reproduced.

**What would change it.** For two programs on one computer, a lock of the operating system held during a save would close that gap cheaply. Across computers no such lock exists.

## 2. A drive that cannot confirm a write still counts as saved

**What.** After writing a file, the program asks the system to put it on the disk and checks the answer. The answers that mean "this file system cannot do that" (EINVAL, ENOTSUP, EOPNOTSUPP, ENOSYS) count as success; every other error fails the save (`SafeSave.h`, `SaveBatch.cpp`, `Backup.cpp`).
Since 0.93.0 the same is asked of the folder's entry after the files of a save are in place (a folder sync, `savebatch::syncFolder`). Here too, "cannot do that" counts as success (the four answers above), but every other error (EIO and the like; since 0.102.0 also EBADF, EACCES, EPERM and a folder that cannot be opened) fails the save: the journal and the temporary files stay, the changes stay marked as unsaved, the message says that the drive reported an error, and the next save or opening finishes the save from the journal. A drive that answers a folder sync with an error already when a project is opened or made is recognized once (`probeFolderSync`) as one that cannot sync folders, and is remembered for the rest of the session; its saves are then not told as failed.

**Why.** Some network and FUSE folders give that answer to every such request although the write went through. Counting it as a failure would turn every save in such a folder red, for good: the writer could not work there at all, and nothing would be safer for it, because the program cannot make such a folder confirm anything. A real error on a drive that normally syncs is another matter: there the answer is information, so it is not swallowed. [recorded: comment in `SafeSave.h`, `SaveBatch.cpp`, and `docs/dev-notes/saving-and-safety.md`, 0.93.0; these answers are among the faults the system test injects]

**Cost.** In such a folder "Saved" means "handed to the file system", not "confirmed on the disk". A power cut can lose more there than on a local disk. The probe judges a drive once per session; a drive whose folder sync only starts to fail later is treated as a real error.

**What would change it.** A note, once per folder, that says so. (Help > System Information already lists a project on a network folder under "Things to look at".)

## 3. The view's state does not turn the save red

**What.** The window's layout and the place in each document are kept per computer in *settings/ui-<computer>.json*. If writing that file fails, the save still counts as saved; the file stays marked and is written with the next save (`Project::writeUiState`).

**Why.** The red sign means one thing: writing is not saved. A failed view file shown as a failed save would tell writers that their text is in danger when it is not, and a sign that gives false alarms is read less carefully on the day it matters. [reasoning]

**Cost.** After a crash the window can come back as it was some saves ago.

**What would change it.** Nothing in the reason. A separate, quiet note would be possible.

## 4. A backup enters the backup folder in one step, under its final name

**What.** A backup is packed and checked in the program's own work folder. Into the backup folder it is moved (same drive) or copied straight to its final name, never over a file that is there, then read again and compared; a copy that fails or differs is removed (`Backup.cpp`, `putInPlace`, `copyInto`).

**Why.**
- On one drive the move is a single step: a program that watches the folder never sees half a backup. [recorded]
- Programs that watch a folder (sync clients) act on file events. One file created, written and closed is what any saved file looks like, and every such program must handle it. A temporary name followed by a rename is two names for one file: more events, and more ways for a watcher to act on the wrong one. [recorded: `docs/dev-notes/saving-and-safety.md`, 0.90.3]
- The folder then holds only names the program gives its backups. That keeps the clean-up's rule simple: it counts and deletes only its own names and leaves every other file alone. The rule exists because copies made by a sync client once counted as backups and pushed real ones out of the folder. [recorded: the same notes]

**Cost.** On another drive, a watcher that reads the file before it is closed gets an incomplete backup under the final name; a watcher that waits for the close does not. The alternative, a temporary name inside the backup folder and a rename, avoids this and brings the two names back. In the one case that was examined (2026-11), the temporary name was not what caused the trouble. So the choice between the two ways is a weighing of two small risks, and the other way is defensible.

**What would change it.** A sync program shown to upload files that are still open and to keep the incomplete upload.

## 5. Encryption at rest is optional, and it is OpenPGP

**What.** Since 0.99.0 the writer can lock backups and projects with a key (File > Options > Encryption). It is off until keys are made. Locked files are OpenPGP files: a backup is `<name>.zip.gpg`, and a locked project is encrypted file by file. Everything is locked to two keys, the writer's key and a recovery key. The keys are version 4 keys on Curve25519 (an Ed25519 key with a Cv25519 subkey), the files use the integrity-protected packet of OpenPGP with AES-256, and the layer is RNP with Botan, built into the program. Without keys, and for a project in Scrivener's format, a project is still a folder of ordinary text files and a backup an ordinary ZIP file. (The audits' findings CY-F03 and QBA-S03 asked about this: before 0.99.0 the answer was that the program does not encrypt; this entry replaces that answer.)

**Why optional.**
- The writing must stay readable without the program, on the day the program itself is broken. [recorded: manual, "Opening your files without Quillbinder"] A project that is not encrypted stays what it was. A project in Scrivener's format must stay one Scrivener can open, so it is never encrypted. [recorded]
- Encrypting the drive or the home folder (LUKS, fscrypt, BitLocker) protects everything at once; the program's own encryption is for what leaves that drive: backups on sticks and in the cloud, and projects in folders that a sync program carries. [reasoning]

**Why OpenPGP and not age.** The format has to open in tools the writer already has on a desktop: Kleopatra and GnuPG on Linux, Gpg4win on Windows, the `gpg` command. age is smaller and simpler, but no common desktop program opens it, and the manual's way out ("open the file without Quillbinder") would need a command line tool the writer must find first. [reasoning] On Android the way out is the PC, because OpenKeychain is no longer developed. [recorded: manual]

**Why version 4 keys on Curve25519.** GnuPG 2.5 does not take version 6 keys, and the post-quantum keys of 2.5 are not what Kleopatra and Gpg4win handle today; version 4 on Curve25519 is read by GnuPG 2.4 and 2.5 and by RNP, small and fast. Keys of other kinds (RSA, versions 5 and 6, other curves) are refused with a message. [recorded: `docs/dev-notes/saving-and-safety.md`, 0.99.0; the suite v0990e runs both GnuPG versions]

**A key for every project, and one for every device (0.113.0).** The writer's decision of 2026-12-29: whoever has the key to one project must not be able to look into the others, a device that is let in gets the key by itself, and there is no general recovery key ("a single point of failure"). The files stay as they were, locked to two keys; the project's own key takes the place of the writer's, and the project's own recovery key that of the general one. The project's secret key is locked once more for each device that has access, in a small signed file in the project, so letting a device in changes no other file; taking one away needs a new project key and all files encrypted once more. Only the owner's devices let others in; somebody else's device may do it only when the owner has allowed that for this device (the writer, 2026-12-29). The recovery key's secret part lies in the project and in every backup, locked by six words that are shown once, on a sheet for that project. The price: one sheet of paper for each project. The program keeps no list of the words. [recorded: the writer; `src/core/crypto/ProjectKeys.h`, `docs/dev-notes/live-sync.md`] What follows about one key and its passphrase holds for projects from before 0.113 that were not changed over.

**The recovery key.** Every file is locked to the writer's key and to a recovery key. The recovery key's secret part is written once into the key folder, locked by its own passphrase, and the recovery passphrase is shown once on the screen to be written on paper and is stored in no file: the stick alone or the paper alone opens nothing. A forgotten passphrase or a lost stick then does not lose a manuscript. If both keys are lost, the text is gone; there is no back door. [reasoning]

**The remembered passphrase and what it means.** The passphrase of the writer's key can be kept per device in the system's key store (KWallet, the Secret Service, the Windows Credential Manager, the Android Keystore), so that it is typed once on each device. Anyone who is logged in to the system as the writer, or a program running as the writer, can then open the projects of that device; this is the same limit as for the open project's text in memory and on the clipboard, which encryption at rest does not protect. "Forget the passphrase on this device" removes it. [reasoning]

**Cost.** A forgotten passphrase together with a lost recovery passphrase is a lost manuscript. Locked files cannot be searched by other programs, and a sync program carries them as whole files. Snapshots, the trash and older backups made before the switch stay as they were made until they are replaced.

**What would change it.** A common desktop tool that opens age files; version 6 keys in GnuPG's stable release and in Kleopatra; a weakness in RNP or Botan that the security watch reports.

## 6. The lock file names the computer and the user

**What.** The lock holds the computer's name, the user name, the program's version and process number, two times, and a code that tells computers apart. A name of one's own can be set (File > Options > General > Saving); the user name is then left out. The lock is not in backups (manual).

**Why.** The lock exists to tell a person what to do: "open on Laptop since 14:03" sends them to the laptop. A number nobody can read cannot be acted on. The process number lets a computer see that a lock is its own and that its program is gone, so that a crash on the same computer is not shown as "open elsewhere" (`syncsafe::judge`). The code separates two computers with the same name. [reasoning from how the code uses these fields]

**Cost.** Everyone with access to the shared folder sees these names.

**What would change it.** Nothing in the purpose. The default could be a name chosen at the first start instead of the computer's name.

## 7. New project folders get the system's ordinary permissions

**What.** Folders and files are made the way every program makes them: the system's settings (the umask, the parent folder's rules) decide who may read them. A file that is replaced keeps the permissions it had (`Project::create`, `Batch::stage`).

**Why.**
- Who may read a user's files is decided by the system's owner, through the home folder's permissions and the umask. A program that forces a stricter mode of its own overrides that choice where it was made on purpose (a folder shared with a co-author, an editor's account) and breaks it without a word. [reasoning]
- On drives that keep no such permissions (FAT, exFAT, many network and sync folders) a forced mode does nothing, and promising privacy there would be false. [reasoning]
- Keeping a replaced file's permissions follows the same rule: what the owner set stays. [recorded: code]

**Cost.** On a computer with several accounts whose home folders are open to each other, another account can read a project.

**What would change it.** A choice "private project" when a project is made, which gives the folder to its owner alone where the drive can do that.

## 8. Signatures are checked when something is installed; a plug-in folder of one's own stays open

**What.** A program update is installed only with the project's signature, and an installed update is checked against its signed list of files when the program starts (`Launcher.cpp`). An official add-on is checked when it is installed. An unsigned add-on installs only from the command line with `--allow-unsigned`, and never as a program update (`Addons.cpp`, `SECURITY.md`). Libraries in the user's own plug-in folder and in installed add-ons are loaded at the start without a new check (`PluginManager.cpp`).

**Why.**
- A signature answers one question: does this come from the project? It is asked where that is decided, at installation, and for the program itself at the start, because the program is what everything else relies on. [reasoning]
- The plug-in folder exists so that people can extend the program (compile formats, importers, tools) without the project's consent. The program is open source, and an add-on is a program like any other on the computer. A check at loading would have to refuse exactly these. [recorded: `SECURITY.md`; manual, section 20]
- Whoever can put a file into that folder already acts as the writer and can read every manuscript directly. A check at loading does not hold such an attacker off (entry 9). [reasoning]

**Cost.** A library changed or planted in the data folder runs with the next start. This matters where someone else can reach the data folder: it must not lie in a shared or synced place (on Windows the data is inside the program folder).

**What would change it.** Add-ons from people a writer has no reason to trust. Those would have to run outside the program with limited rights, which is a different design.

## 9. The line that is defended: other users and outside input, not programs of the same user

**What.** The link to the writing tools is a socket only the user can reach (`ToolHost.cpp`). Archives, packages, imported files and web pages are checked: names that leave the target folder are refused, sizes are limited, packages need signatures (`Zip.cpp`, `PathSafety.cpp`, `Addons.cpp`). Nothing guards against a program that already runs as the writer, for example one that swaps a folder for a link while a backup is unpacked.

**Why.** Linux and Windows do not separate the programs of one user from each other. Such a program can read the project files, change the program's settings or attach to the running program; no check inside Quillbinder stops it, and each attempt adds complexity to the code that saves the writing. The effort goes to the lines that can be held. [reasoning; the security audit of 2026-11-20 names the same limit as its own non-goal]

**Cost.** Malware that runs under the writer's account is not stopped by the program.

**What would change it.** A packaging that the system itself confines (Flatpak with portals, for example).

## 10. The automatic save makes its bytes in the window's thread and writes them in another

**What.** The automatic save turns the changed documents and the project file into bytes in the window's thread, as before (`Project::saveImpl`); the writing of those bytes (each file written beside its place and synced, the journal, the renames, the folders' syncs: `savebatch::Batch::writeFiles`) runs in a thread of its own, and the steps that count the save as done (the marks "not saved" cleared, "Saved", or the failure told) follow in the window's thread (`Project::finishWrite`). Only what changed is written. One write runs at a time: a save that comes due meanwhile waits and then takes the newest state; File > Save, closing, quitting, a backup, Save As and every write outside a save into the project's folder wait for the write that runs. Backups are packed in a thread of their own. A shared project (Live Sync) saves in the window's thread as before. A project in Scrivener format (F1, 2026-12-06): its working copy is written as above, and then the quick sync of its .scriv is decided in the window's thread (what changed, the bytes, the conflict copies: `scrivener::planSync`) and its files, the .scriv's fingerprint and the sync state are written by a thread of their own (`scrivener::runPlan`); a sync that needs the disk as it is after its writes while it decides (a file copied or removed, the .scrivx's stamp) writes them at once, as before. A failed write of the .scriv leaves the state's entries of the files it did not write as they were and no fingerprint (the next opening reads the .scriv again). The first save of a .scriv read at its opening is written the same way while the window's thread waits with its events running (`Project::saveInThread`).

**Why.**
- During the making of the bytes nothing can change, so what is written is one consistent state, without a copy of every document and without locks around every edit. The texts are Qt documents that belong to the window's thread; the bytes are the copy, and the writer thread touches nothing else. [reasoning]
- The writing is what waits for the disk: measured on 2026-12-03 (0.100.0, system test S-R02, a test VM whose disk was shared with another busy VM): automatic saves of up to 2.1 s (the texts 0.4 s, the project file 1.7 s, nearly all of it waiting for the disk), and typing held up for up to 1.8 s; on GitHub's Windows machines a save waited up to 10 s now and then in the write to disk (`_commit`, `MoveFileExW` with write-through), with freeze reports in 4 system-test cases and typing-gate peaks of 0.2 to 0.8 s in 4 more. [recorded: the runs' timing lines]
- F1, Windows' system test with the working copy's write moved: the freeze reports left were all in the Scrivener format's writing (the first save of a large .scriv read at its opening: S-E05, C-11, C-24) and one key 288 ms late in S-D01's project in Scrivener format. [recorded: win-st/f1-155]
- What was written counts as saved only when nothing changed while it was written: a change during the write keeps every mark of that save, and the next save writes the newest state (what it finds on the disk unchanged it marks as saved without writing it again). So no change can be marked as saved by a write that did not hold it. [reasoning; checked by `qb_v064_tests` with a held write]

**Cost.** A save's bytes are held in memory until they are written (the changed texts, not the whole project). The window's thread still reads the files it compares with (a text changed elsewhere) and makes the bytes; on a very large project that part stays in the window's thread. The kind of a failure is noted in the writer thread and carried over (not for the .scriv's writes: their failure is told by its text). The .scriv's writes keep the order of their decision, so an operation of the sync that needs the disk first makes them in the window's thread; a full sync (File > Save, closing) writes in the window's thread as before. [reasoning]

**What would change it.** Typing held up by the making of the bytes on very large projects (then the documents would be copied and turned into bytes elsewhere too), or a fault of the writer thread that the checks do not catch.

## 11. The program is under the GNU GPL from 0.100.0

**What.** Quillbinder's own source is under the GNU General Public License, version 3 or (at the user's option) any later version (SPDX `GPL-3.0-or-later`, `LICENSE`, `NOTICE`). Versions from 0.80.0 to 0.99.x were published under the Apache License 2.0 and versions up to 0.70.0 under the Zero-Clause BSD license; copies of those versions keep the license they came with.

**Why.**
- Parts that are under the GPL, such as the phonemizer espeak-ng (GPL-3.0-or-later) that Read Aloud's Kokoro voices need, can only be used in a program that is itself under the GPL. The earlier licenses are permissive and would have kept those parts out. [recorded: the change is listed in `docs/CHANGES.md`, 0.100.0]
- "Or later" is the ordinary choice and nothing in the source says otherwise; the libraries the program links (Qt under the LGPL 3, parts under the Apache License 2.0, MIT and BSD licenses) can be combined with a GPL 3 program. [reasoning; this is not legal advice]

**Cost.** Whoever passes the program on, changed or not, must offer the source code and keep the same license; a closed-source product cannot include it. Add-ons that are loaded into the program's process are best under a GPL-compatible license too (`docs/official-addons.md`).

**What would change it.** A part that is needed and cannot be combined with the GPL, or a decision of the project to return to a permissive license (which only the holders of the copyright in all the code can make).

## 12. The parts of the program come back after the update from 0.99.0 (audit BUILTIN-8)

A writer who removed an official add-on in 0.99.0 gets it back, switched on, with the first start of 0.100.0, because it is a part of the program now (it can be switched off, not removed). The program cannot tell a removed add-on from one that was never installed, so it shows a notice once ("These parts are now part of the program and are switched on: ...") to a writer who had an add-ons folder before. A part switched off before stays switched off.

## 13. On a tablet the projects lie in the shared Documents folder (Android, audit ANDROIDPKG-8)

**What.** With the writer's access to the tablet's files, Quillbinder for Android keeps projects, backups, exports, the Scratch Pad's notes and Speech Transcription's recordings in `Documents/Quillbinder` (`android/MobileFiles.cpp`). The program's own data (keys, the wallet, crash reports, the parts' markers) stays in the app's own folder; on Android 9 and 10 that is the app's private folder (`core/Paths.h`, 0.100.0).

**Why.** A writer must reach the work from the tablet's Files app and from a computer, keep it when the app is removed or the tablet is replaced, and back it up with the tablet's own means. In the app's private folder Android deletes the projects with the app, and no other program can open them. [reasoning]

**Cost.** Android separates apps from each other where Linux and Windows do not (entry 9), and this choice gives part of that up: every app with the storage permission (Android 9 and 10) or "All files access" (Android 11 and later) can read and change the projects and backups in `Documents/Quillbinder`. The built-in encryption (entry 5) covers that; it is off unless the writer turns it on.

**What would change it.** Android's own document access (folders chosen through the system's picker) for whole project folders, which Qt does not offer as folders today; or the encryption switched on by default on a tablet.
