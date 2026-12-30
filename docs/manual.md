# {{APP}} User Manual

{{APP}} is a writing studio for long texts: novels, screenplays, plays, comic scripts, theses, and nonfiction books. You write in small pieces (scenes, sections, notes), arrange them freely, and at the end *compile* them into one manuscript.

This manual covers version {{VERSION}}. Press **F1** at any time to open it, and it opens at the part that fits what you are looking at: the document, the corkboard, the outliner or Combined Text, the binder, the tab of the inspector that has the keyboard, or the dialog that is open (a dialog that has no part of its own opens the start). The window has a **contents list** on the left (a click on a heading jumps to it) and a **search field** above the text: press **Ctrl+F** to go to it, type a word, and **Return** shows the next hit, **Shift+Return** the previous one (the **Next** and **Previous** buttons do the same); the line beside the field says which hit of how many is shown, and every hit is marked in the text. What is meant for people who build {{APP}} (plugins, packages, the project's folder in detail, environment variables) is in the developer guide, **Help > Troubleshooting and Development > Developer Guide: Updates and Add-ons**.

---

## 1. First steps

### Getting the program

{{APP}} is downloaded from the **Releases** page of its project page, https://github.com/Shelin-boop/Quillbinder_Collection/releases. Each release has the program as one file (*{{APP}}-&lt;version&gt;-x86_64.AppImage*), a program update for those who already have an AppImage of {{APP}} (section 17), and the add-ons (*.qbpkg* files, section 17). Make the AppImage executable (right-click > **Properties** > **Permissions** > *Is executable*, or `chmod +x` in a terminal) and double-click it; **Help > Add to Application Menu** puts it into the menu of your desktop. The file *SHA256SUMS.txt* of each release lists the checksums of its files.

**{{APP}} is {{LABEL}} software.** Keep backups of your projects (section 15) and a copy of your manuscripts outside the program.

### Starting a project

When {{APP}} starts without a project, the **start window** opens:

- **New Project**: choose a category and a template (for example Blank, Novel, Novel with Parts, or Short Story), type a name, choose where to save, and click **Create** (it is gray until there is a template, a name and a folder; a line says what is missing). **Format** decides how the project is stored: as a {{APP}} project (the standard) or as a Scrivener 3 project (*.scriv*), so that you can also open it in Scrivener (section 14, *Working in Scrivener format*). **Paper** (since 0.112.0) sets the paper of the pages on the screen, of compiled files, and of the printer in one step; you can change each of them later (section 4, *Paper size and margins*). For a template of your own, **As in the template** keeps what the template has.
- **Recent Projects**: double-click a project you worked on before. A project that is not there right now, such as one on a drive that is not connected, stays in the list as "(not available)": connect the drive and open the window again, show where the project is now with **Locate…**, or take it off the list with **Remove from List**.
- **Open Other…**: find a project on your disk.
- **Import Scrivener Project…**: make a {{APP}} project from a Scrivener project (see section 14). To keep working on the Scrivener project itself, open its *.scrivx* file with **Open Other…** instead.

{{APP}} reopens the last project when it starts (you can switch this off under **File > Options > General**).

**The very first start** shows one page with everything already filled in (**OK** keeps it): the backups (whether a project is backed up when it is closed, how many backups to keep, 25 at first, and where), from a Linux AppImage the question whether to add {{APP}} to the application menu (and whether to move the AppImage to *~/Applications*), and the note about the check for updates with its switch. The welcome project opens when you press **OK**; no empty program window shows before it. All of it can be changed later in **File > Options**; there, under **General > Startup**, is also the choice which settings come first, a project's own or always the program's (section 16, *Settings for one project*).

### The welcome project, the Quick Start Guide, and the guide to the NAS server and encryption

The first time {{APP}} starts, it opens the **welcome project**: a short project that shows, one page each, what {{APP}} has beyond the usual. Its 22 pages (since 0.112.0) stand in five folders: **The Window** (the icon bar, a zoom for every part of the window, themes, profiles), **Your Story** (sticky notes, tables and pictures, mind maps, object sheets, the comments of a whole folder), **Helpers on Your Computer** (Read Aloud, Speech Transcription, Handwriting, Translation Helper), **In and Out** (Compare and Transfer, Scrivener projects, paper and compile) and **Devices and Safety** (Live Sync, a server on your NAS, encryption, what protects your text, updates and add-ons), and **Where Next** comes last. Begin with the document **Welcome** at the top of the binder; its links lead to every stop of the tour. If you have a copy from an earlier version, **Help > Welcome Project...** and **Make a Fresh Copy** bring the new one. Nothing you do in the welcome project can harm your own projects. (A project given on the command line, or a double-clicked project file, opens instead; the welcome project then comes at the next start.)

The welcome project is saved as "Welcome to {{APP}}" in your *Documents* folder. **Help > Welcome Project…** opens it again as you left it, or makes a fresh copy to start over (**Make a Fresh Copy**; the old copy goes to the desktop's trash). Delete it whenever you like; the command makes a new one.

**Help > Quick Start Guide** shows on one page where the important settings are (themes and dark mode, colors and fonts, formatting, zoom, toolbars, shortcuts, backups ...) and sums up what {{APP}} can do.

**Help > NAS Server and Encryption Guide** (since 0.112.0) goes step by step through everything that belongs to a server on your NAS (section 21) and to encryption (section 15): the Docker app and the compose text, the devices, the keys, the locks, the token (ESP32) with its light and its button, what to do when something is lost, and what to look at when something does not work. Buttons in its text copy the compose text and the token's program, or save them as files.

**Help > Encryption of Projects** (since 0.113.0) explains encryption on one page: what it does and what it does not do, how you encrypt a project, and what to do when a device or the paper is lost. Its button **Decrypt a Project...** makes a copy of an encrypted project or backup that everybody can read: choose the project's folder or a backup, and the program finds the files by itself. On a device that has access there is nothing to type; elsewhere the six words of the recovery sheet open it, and for a project from before 0.113 the key file with its passphrase. The copy goes into a new folder at a place that you choose, and the project stays as it is. The page also has the commands that do the same without {{APP}}, with the free program GnuPG.

### Saving

You never need to save by hand. {{APP}} saves automatically a few seconds after you stop typing, when you switch to another program, and when you close the project. If you type on, it saves in the first short break (a breath between words) once 5 seconds have passed, and after 10 seconds at the latest even without any break. **Ctrl+S** saves immediately if you want to be sure.

Every file is written under a temporary name first and replaces the old one only when it was written whole and the computer has put it on the disk. If the disk is full or the drive fails while saving, the old file stays as it was and your changes stay in the window until saving works again.

**The automatic save never holds up your typing.** It takes what you changed as it is at that moment, and the writing to the disk then runs beside your work, so a slow or busy drive (a network folder, a nearly full disk, a sync program at work) no longer makes the keys wait. **Saved** shows only once the files are on the disk. What you type while a save is being written goes into the next save, which follows as soon as that one is done. **Ctrl+S**, closing the project, quitting, a backup and **Save As** wait for a save that is still being written and then save the newest state. (A project shared with Live Sync saves as before, in one step.)

**The save state is always on screen** (0.70). The footer bar of the first editor (the empty stretch between the folder total and the word count, or at the left of the other footer bars) says **Saved**, **Not saved yet** (a few seconds after you typed), or, on a red ground, **Not saved: the last save failed at 14:03**; while saves fail, the window's title carries a mark as well. A failed save also shows a message that names the documents not saved and offers **Save Texts Elsewhere…**; it never takes the keyboard, so the next key you type still goes into your text. The program tries again by itself (every 15 seconds at first, then every minute), the message comes again after five minutes of failing, and the red sign stays until a save has worked. Mind maps are saved and checked the same way: a board that cannot be saved is kept in the window, counted as not saved when you close the project, and goes into the emergency copy. **A message that is cut off** (since 0.100.0): when a message in the footer, or in the message line under the binder, is too long for its place (or is shrunk to a mark), click it: a small window shows the whole text, scrolls when it is long, and has **Copy** (the whole text to the clipboard) and **Close**. It works the same on a tablet.

**Short messages** (0.93.0; since 0.103.1 at the right of the bottom line). The bottom line of the window is one row in one color: the binder's foot (Live Sync's status and button, the gear menu), the footer bar of the editor (text settings, zoom, the save text, the word count, the target) and, under the inspector, the program's short messages ("Saved again: all changes are on the disk.", the result of a backup, the notes of the binder, of the add-ons and of the AI models, Read Aloud's **Preparing Voice** and **Playing Voice**). Since 0.104.0 the line has the window's color along its whole length, also under the inspector when a theme gives the inspector's strips another color, and the inspector's Zoom list is gone from it (the inspector zooms with Ctrl+mouse wheel, as every other part). A message shows for its seconds; a note that lasts (a read-only copy, Read Aloud while it reads) stays until it ends. A message too long for the place ends in "..."; rest the pointer on it to read it all, or click it. While the inspector is hidden, the messages appear in the footer bar of the first editor (the left or upper one when there are two), in the place of the save text, and the save text comes back after them. A message too long for the place is shortened; rest the pointer on it to read it all. In a very narrow editor the text is replaced by a small colored mark (green saved, yellow not saved yet, red failed) with the text as its tooltip. In focus mode, and while no project is open, nothing is shown.

**Files {{APP}} will not write over** (0.70). A text file that is damaged (an RTF file whose beginning is broken or that is cut off) or that another program saved in another character encoding (a Markdown file saved as Windows-1252 or UTF-16, for example after editing it outside the program) is shown as far as it can be read and cannot be edited; a message says so, and the file is never changed. Copy its text into a new document to go on, or save the file in UTF-8 in the program that wrote it, then close and reopen the project; or roll it back to one of its snapshots (since 0.81.1): the damaged file is kept as a copy in *settings/conflicts* of the project folder first, and the snapshot's text becomes the document's text, which can be edited and is saved again. Merge Documents and Split refuse such a document with the reason, and Project Replace, Convert Quotes and style changes leave it as it is and name it. If a command changes it all the same, the changed text is not lost: it is kept as an RTF file in *settings/conflicts*, and a message says where (0.81.1). A mind map file that cannot be read is treated the same way. Characters that cannot be stored (control characters from pasted data) are left out as before; a short message in the footer bar now says so once per document.

**A save lands as a whole** (0.65). When one save writes several files (a new document's text and the project file, a text and its pictures, the Objects sheet), all of them are first written beside their places, then listed in a small journal (*settings/journal.json*), and only then put in place together. If the program or the computer stops in the middle, the next opening finishes that save from the journal, or, if the journal was not complete yet, leaves the project as it was at the save before; a notice says which. A journal that cannot be read (a disk fault) is never taken for an empty one: it and the files of its save are kept in a folder in *settings/conflicts*, nothing is put in place or deleted, and the notice says so (0.81.1). In a sync folder, the journal of a save of the other computer is left alone for 15 minutes (that save may still be running there, or its files still arriving): this computer does not save the project meanwhile and tries again by itself, and if the other computer stopped during that save, this one finishes it after those 15 minutes (0.81.1). If one file of a save cannot be written, none of them replaces anything, and your changes stay in the window for the next try. Since 0.93.0 a drive that reports an error when a folder is synced after the files were put in place (a real error, not a file system that cannot sync) makes the save count as failed: the journal stays, the message says that the drive reported an error, and the next save or opening finishes the save from the journal. While a journal that cannot be read could not be moved aside (the folder *settings/conflicts* cannot be written), no save writes a new journal over it: the save waits, its message names the file, and the program saves by itself once the file can be set aside. A temporary file of an earlier save that is in the way is moved aside, never written over. A folder sync that fails before anything is replaced is a clean failure: nothing was changed. When the error comes after the files are in place, the program notes what is on disk (so the retries do not report false "changed elsewhere" conflicts and write no pictures twice), and it syncs the folder again with every save: "Saved" always follows a folder sync that was checked. A file system that answers a folder sync with an error already when the project is opened is remembered as one that cannot sync folders, and its saves are not told as failed.

If you log out or shut the computer down while {{APP}} is open, it saves everything before it ends (no backup is made then). If that save fails (a full disk, a drive that is gone), the texts and notes that were not saved (and, since 0.93.0, the project file as it is in memory) are written as RTF files into an emergency folder, *~/.local/share/{{APP}}/Emergency*, and the next start says where they are, and how many of the files were written (the notice says "incomplete" and names what is missing when a file could not be written). If it ends unexpectedly, the next start tells you so (section 20, *Crash reports*). Since 0.109.0 the automatic save also keeps which documents the editors show, so that after a crash the project opens at the document you were writing in.

**Closing a project that cannot be saved** asks what to do; **Keep Open** is the default. **Save Texts Elsewhere…** writes the texts and notes not yet saved as RTF files into a folder you choose (another drive, a USB stick), and the project stays open. Since 0.93.0 this emergency copy also holds the project file as it is in the window (the binder, titles and labels), the mind map boards and the changed objects, and it is made when only the binder or the Objects changed too. The message says how many files were written, as "n of m", and names the files that are missing and why; a copy that lacks files is headed **incomplete** (with a warning sign) and never looks like a finished one. A folder that is there is never used again: a second copy in the same second gets a number. The project file in the copy is named like the project file with ".copy" added (so that the folder is not taken for a project by mistake); the README in the copy says how to put it back: close the project, rename the project file in the project folder (it stays as it was), copy the file of the emergency copy there, rename it to the project file's name and open the project again. For a project in Scrivener format the README says the file belongs to the working copy and gives no way back. When nothing was unsaved after all (a retry worked meanwhile), the message says everything is saved and no copy was needed. **Close Without Saving** closes it and loses those changes.

### Where your work lives

A project is a folder named *YourTitle*{{SUFFIX}}. Inside it, every document is an ordinary text file, so your writing stays readable even without {{APP}}. Double-click the *YourTitle*{{FILE}} file inside the folder to open the project. Do not rename or move files inside the project folder by hand.

To find a document's file outside {{APP}}, open *contents-by-title.txt* in the project folder (0.65): it lists every document of the binder with its title, indented by its place, and the files that hold its text, notes or media (for example *content/<id>/text.md*). {{APP}} writes it with each save that changes the binder and never reads it itself. (A project in Scrivener format has no such list; Scrivener's *.scrivx* names its documents.)

A project should be open in only one window at a time. If it is already open in another window or on another computer (for example through a synced folder), {{APP}} warns you before opening it. Starting {{APP}} again with a project that is open in a window of the program (from the file manager or a desktop shortcut) brings that window to the front instead of opening the project twice; another project opens in a window of its own.

**A project in a synced folder** (OneDrive, Dropbox, Nextcloud, Syncthing, or any other sync program) can be used on several computers, one at a time. Close it on one computer and let the sync program finish before you open it on the other. {{APP}} helps with that on the level of files, whatever the sync program is:

- While a project is open, a small lock file in it names the computer and is renewed every few minutes. It holds the computer's name, your user name on it, the program's version and process number, when the project was opened and when the lock was last renewed, and a code that tells computers apart (a hash, not readable as a name). Everyone with access to the shared folder can see these. In **File > Options > General > Saving**, **Name of this computer in shared folders** sets a name of your own ("Laptop"); it is used instead of the computer's name in lock files, in the names of kept versions and in *settings/ui-<computer>.json*, and your user name is then left out. On another computer, opening the project then shows that computer's name, since when it has the project open, and its last sign of life; **Open Anyway** or **Cancel**. A lock that has not been renewed for more than 15 minutes (the project was not closed there, or that computer is off) is shown as left over, and **Open** is the default.
- If the project is opened on another computer while it is open here, a notice says so and offers to close it here. It never takes the keys you are typing with: **Keep Working** is its default, and on a tablet it lies inside the main window, over its lower right corner.
- If a file of the project was changed elsewhere (on another computer through the sync program, or by another program) after {{APP}} read it, and it was changed here too, the other version is kept before yours is saved: as a **snapshot** of the document (compare it in the inspector's Snapshots tab) and as a copy in the project's folder *settings/conflicts*. A notice says which documents. If the other version cannot be kept (for example because the disk is full or *settings/conflicts* cannot be written), yours is not saved over it: saving fails with a message that names the file, and your changes stay unsaved until the other version can be kept. A document you only looked at here is never saved over a newer version from elsewhere.
- Opening and closing a project without changing anything changes none of its files; the window layout and the places you were in each document are kept per computer (*settings/ui-<computer>.json*). In Scrivener format the *.scriv* is not touched either, and it gets a lock file of {{APP}} (*quillbinder.lock*) while it is open; Scrivener does not read it. Before every save into the *.scriv*, {{APP}} looks for Scrivener's own lock: if Scrivener opened the project after {{APP}} did, nothing more is written into the *.scriv* (a notice says so once, then a short message in the footer bar); your changes stay in {{APP}}'s working copy. Close the project in Scrivener and save again (**File > Save**). If you close the project here first, the changes go into the *.scriv* the next time you open it here; where Scrivener changed something in the meantime, its version is read.
- If the project lists text for a document whose file has not arrived on this computer yet (the sync program is not finished), a notice names it after opening; that document is shown empty, cannot be edited, and nothing is saved in its place. Close the project, wait until the sync program is done, and open it again. The same holds for a text that could be read only in part (0.65).
- A file changed elsewhere is noticed also when it kept its size and its time (some sync programs set the time themselves): {{APP}} compares its content with what it read or wrote (0.65).
- The content decides in the other direction too (0.92.0): a file whose **time alone** changed is no other version. Some sync programs set a file's time again a few seconds after {{APP}} wrote it, when their upload is done; nothing is kept for that, no notice comes, and the file is not written again. A project file that already holds what a save would write is left alone as well, so a save that changes nothing gives the sync program nothing to carry.
- The notice **Other Versions Kept** has the button **Don't Show Again Until {{APP}} Is Closed**. The other versions are still kept as snapshots and as copies in *settings/conflicts*; only the notice stays away until you quit the program. The next start shows it again.
- **A padlock on what another device works on (0.92.0).** While a project is open, each device also notes, beside the lock file, which documents it has open in an editor or has changed since it opened the project. When a second device opens the project, its binder shows a small padlock at the right end of those documents' rows, and on the folders around them. Point at the padlock: the tool tip names the device and when it opened the project. It is a hint, not a guard: nothing is blocked, and you can still edit the document. The mark travels through your sync program, so it can be some minutes old; it needs 0.92.0 or newer on both devices (Scrivener announces nothing). A list whose device has shown no sign of life for more than 15 minutes is not shown. The note is a small file per device (*settings/lock-work-…json*; for a project in Scrivener format *quillbinder.lock-work-…json* in the *.scriv*); it holds the device's name as in the lock file, the time and the documents' internal numbers, no titles and no text. It is written only when the list changes, never per keystroke, it is removed when the project is closed, and it is left out of backups.
- **Scrivener format, two computers** (0.65): documents added to the *.scriv* elsewhere (Scrivener on another computer) while the project is open here are kept, and the binder that names them is not replaced; a notice asks you to close the project and open it again, which shows both their documents and yours. Pictures, PDFs, audio and video files and mind maps changed in the *.scriv* elsewhere are kept as they are (before, the version here was copied over them); when one was changed on both sides, the other version is kept in *settings/conflicts* first.

A project in **Scrivener format** is a *YourTitle.scriv* folder instead; open it with its *.scrivx* file. {{APP}} saves your changes into it, so the project stays a Scrivener project. **File > Save As…** saves a project under another name or in another place, in either format (section 14).

### Privacy: what leaves your computer

By itself, {{APP}} contacts the internet for one thing only: to look for updates. It fetches one small file, sends nothing about you, and you can switch it off in the Help menu. (Section 17, *Checking for updates*, says exactly what is fetched and when. Before 0.92.0 the program did not look for updates at all.) There are no usage statistics and no crash reports. Everything else goes on the internet only when you start it or have switched it on. This is the whole list:

| What | When | What is sent | To whom |
|---|---|---|---|
| The check for updates | once a day at a start, unless you switch it off; or when you press **Check for Updates Now** | the program's name | the project's page on GitHub |
| Downloads: an update, an add-on, a dictionary, an engine, a language model | when you press the download button; the voices that belong to a Qwen3-TTS model you have downloaded (Read Aloud, section 16) also by themselves, when they are missing for the language you read in | the name of the program or the add-on, for some the version | the project's releases on GitHub; the speech model, the small voices of Read Aloud (Pocket TTS, Phonon) and the large file of the Translation Helper's model Hy-MT3 7B: Hugging Face |
| **File > Import > Web Page…** | when you import a page | a common browser's name, your system's languages | the site of that page and its pictures |
| A link you click | when you click it | what your own browser sends | the site, in your browser |
| Live Sync in your network (section 21) | while Live Sync is on (off at first) | an announcement with an id that changes every hour; your shared projects, encrypted | your paired devices in the same network, nobody outside it |
| Live Sync over the internet (section 21) | while that is on as well (off at first) | to the sync server: your device's connection key, its addresses and the server's secret; directly to the devices you invited, encrypted: your shared projects | the sync server you chose (never any project data) and the devices you let in |
| {{APP}} Server on your NAS (section 21) | while you run it there | your shared projects, encrypted; the server's setup page, **not** encrypted (the password and the names of your devices and projects, never any text of them) | the devices you let in; the setup page: the browser you open it with, in your own network. The server calls nobody on the internet; when you chose a key file or a token as a lock for encrypted projects (since 0.112.0), it asks the device in your network that holds the file, and the token, once a minute. Your NAS's Docker app fetches the server itself from GitHub when you set it up or update it |
| The Translation Helper with your own translation server (section 10) | while you have it switched on (off at first) | the text you translate, with **Context** also the sentences around it, encrypted | your own computer, which allowed this device, in the same network or your VPN; nobody outside it |

As with every connection, the other side sees your computer's internet address. Three of these in more detail:

- **File > Import > Web Page…** fetches the page you name and its pictures from that site. Like a browser, it sends the name of a common browser (Firefox on Linux), the languages of your system (for the page's language) and, like every connection, your computer's internet address.
- **Downloading a language model** for the add-on Translation Helper (section 10) fetches it from the releases of {{APP}}'s repository on GitHub; only the large file of the model Hy-MT3 7B comes from its maker's page on Hugging Face (huggingface.co). It sends the add-on's name ("Quillbinder-Translation-Addon") and, like every connection, your internet address.
- **Downloading a speech model** (Speech Transcription, section 10) or a small voice of Read Aloud (Pocket TTS, Phonon; section 16) fetches the model from Hugging Face (huggingface.co, a company in the USA). It sends "{{APP}}/<version>" as the program's name and, like every connection, your internet address. A model is installed only when its checksum is the known one. A model file of your own is possible with **Transcription Model...** (section 10).

What others can see of your work:

- **Projects in shared folders** carry a lock file while they are open (see above): computer name, user name and times. Set a name of your own in **File > Options > General > Saving** to leave those out.
- **Author Information** (name, address, phone, e-mail in **File > Options**) stays in the program's settings on this computer; it never goes into a project's own settings. It reaches a manuscript only where the compile format uses the placeholders (<$author>, <$address> ...).
- **Deleted text is not gone everywhere**: snapshots keep earlier versions of a document (**Project > Delete Old Snapshots** removes them), and backups keep the whole project as it was (section 15). Backups are ordinary ZIP files without a password; a backup folder inside a synced folder is uploaded by the sync program.
- **Your files are not encrypted until you ask for it** (0.99.0: **File > Options > Encryption**, see section 15; before that none were): texts, notes, the project's settings and backups are ordinary files, readable by anyone who can read the folder they are in. To keep a manuscript private, keep the project and its backups on an encrypted disk (Kubuntu's installer offers to encrypt the whole disk; for a USB stick or an external drive, KDE's Plasma Vaults or a LUKS-encrypted drive), and keep the backup folder out of shared folders you do not control.
- **Crash reports** stay on this computer until you copy or send one yourself (section 20). They describe the program's state and name the open project and its folder.

### Adding {{APP}} to the application menu

The first time you start the program file ({{APP}}.AppImage), the page of the first start offers to add {{APP}} to the application menu. After that you can start it like any other program, and double-clicking a project opens it. No box confirms the entry; a failure is told. The same page (and **Help > Add to Application Menu**) offers to **move the AppImage to ~/Applications** (ticked at first when the file is not there yet), so that the menu entry starts it from a fixed place where the file stays (the checkbox says so in these words, with no bracket); if the move fails (a full disk, a file of that name already there), nothing is lost: the file stays where it was, the entry points there, and a message says why. If you move the AppImage yourself later, the entry still names the old place: use **Help > Add to Application Menu** again, which writes the file's current place (an older entry is replaced, not doubled). After a move, program updates, the *.before-update* copy and **Help > Troubleshooting and Development > System Information** use the new place at once.

The Help menu's one command, **Help > Add to Application Menu**, follows the state of the entry: it adds the entry while there is none and, once there is one, is called *Remove From Application Menu* and takes away what adding made (the entry file, the icon and the file types) and leaves the AppImage where it is. If you move the program file yourself, remove the entry and add it again.

---

## 2. The main window

The window has three columns:

| Area | What it does |
|------|--------------|
| **Binder** (left) | The table of contents of your whole project: every document and folder. |
| **Editor** (middle) | Shows what you selected in the binder: text, a corkboard of index cards, or an outline. |
| **Inspector** (right) | Information about the current document: synopsis, notes, bookmarks, metadata, snapshots, and comments. |

The first time {{APP}} starts on a screen narrower than 1600 px, the window opens maximized. The window's size, place and state (maximized or not) are saved a moment after each change, so a crash does not lose them. Hide the binder with **Ctrl+Alt+B** and the inspector with **Ctrl+Alt+I** to get more room. **Where a toolbar goes.** While you drag a toolbar to a side of the binder, the editor or the inspector, a line of 2 px in the theme's highlight color runs around that pane, so you see where the toolbar will stand; the line goes when you let go or press Esc. While you work, no line is drawn around the part that has the keyboard (since 0.106.1). That is the window as long as it is wide; a window taller than wide arranges the same three areas differently (next section). The colors and fonts of all three, and of the corkboard, outliner, and focus mode, come from the theme (**View > Themes**) and can be changed area by area (section 16), also with a right-click on the area (**Appearance**). Every project keeps its own look.

The **toolbar** at the top holds, from left to right: the **View** button (binder, collections, inspector, layouts), new document (with a menu for folders, templates, and import), new folder, **save** and **save as** (blue), trash (red), **undo** and **redo**, the **search** button (project search; the arrow beside it lists the other search tools: Find, Project Replace, Find by Formatting), the **quick search** field, the three view buttons (text, corkboard, outliner), project bookmarks, quick reference, comments and footnotes, compile, focus mode, the **microphone** of Speech Transcription (when that add-on is installed), and the inspector button. You decide what it holds (see "Toolbars of your own" below).

The **format bar** below it holds the style, font, size, line spacing, default text formatting, the fonts window, bold, italic, underline, strikethrough, highlight, text color, alignment, lists, the space before and after the paragraph, the indent of the first line and of the whole paragraph, comments, footnotes, inline annotations, and images. Show or hide the two bars with **View > Toolbars**.

**Dialogs.** A window the program opens (Options, Compile, Project Targets ...) is never larger than the screen without the desktop's panels: on a small laptop screen its contents scroll or get smaller, and its buttons stay in view. When it closes, the keyboard goes back to where it was, usually the text, so you can type on at once.

**Where am I?** Double-click the space beside the text (the paper beside the column or the area around it): the binder selects the document beside the click, opens the folders above it, and lets its row blink twice in orange. The editor keeps what it shows. **Navigate > Reveal in Binder** (**Ctrl+Shift+R**) does the same for the document at the cursor.

The **footer** of each editor shows the word and character count (select text to count only the selection) and the target for the document. Click the count for details. When the editor shows a folder (or a document with subdocuments), the footer also shows the **total** of the folder: the words of its own text and of everything inside it, for example "Folder: 12,345 words". The corkboard and the outliner show the same total in the middle of their footer; with several items shown, it is the total of all of them. A click on a total shows its details (words, characters, characters without spaces, paragraphs, and pages), as the count of a text does. The inspector shows it under **Total** in the metadata of a folder, and resting the mouse on a folder in the binder shows it too (with the folder's own words when it has text of its own).

### The menus

| Menu | What it holds |
|------|---------------|
| **File** | Projects, saving, the project format ({{APP}} or Scrivener), backups, import and export, compare and transfer with a Word or LibreOffice file, compile, the papers of the project, printing, file conversion, options |
| **Edit** | Undo, clipboard, selecting, finding and replacing (in the text, in the project, by formatting), moving documents in the binder, writing tools |
| **Insert** | Images, tables, links to documents and objects, web links, comments, footnotes, media timestamps, auto numbers, placeholders, special characters, date and time |
| **View** | The three view modes, the split editor (**Split Editor**), the places of binder, editor and inspector and the saved layouts (**Layout**), the color themes (**Themes**), binder, collections and inspector (and **Quick-Add Keys in the Binder**), toolbars, text editing options (page view, ruler, typewriter scrolling), corkboard and outliner options, label colors, zoom, focus mode, full screen |
| **Navigate** | Back and forward, previous and next document, opening documents in the other editor, in the copyholder, or as quick reference, the editor lock, which editor the binder loads into, the inspector tabs (all of them, under the names of their tooltips: **Synopsis and notes**, **Bookmarks**, **Metadata**, **Snapshots**, **Comments and footnotes**, the mind map, the objects and the tabs of writing tools) |
| **Project** | New documents, project settings (also saved to and loaded from a file), targets, keywords, statistics, writing history, trash, deleting old snapshots |
| **Documents** | Snapshots, renaming, duplicating, splitting, merging, converting, icon, label, status, bookmarks |
| **Format** | Font (with installing fonts), paragraph, style, lists, highlight, copying formatting, revision mode |
| **Window** | Scratch pad, quick reference windows |
| **Help** | **Find Command**, this manual, the Quick Start Guide, the welcome project, the list of all placeholders, the list of keyboard shortcuts, the help for mind maps, the guide to the server on a NAS and to encryption (since 0.112.0), the submenu **Add-ons and Updates** (the Add-on Manager and the check for updates), adding {{APP}} to the application menu (and taking it away), the submenu **Troubleshooting and Development** (system information, crash reports, Open Plugin Folder, the developer guide), Report a Problem, the third-party licenses, About (with the tab **AI models**: the models, their licenses and the details the settings pages leave out) |

**Find Command** (**Help > Find Command…**) opens a window with a search field and the list of all commands of the menus, each with its menu and its shortcut. Type part of a name (several words narrow it down, in any order); **Return** or a double-click runs the chosen command. A command that is off at the moment is grayed and does not run. It has no shortcut of its own.

A submenu shows short names: **File > Import > Files**, **Documents > Split > At Selection**, **Navigate > Open > As Quick Reference**. The shortcut of a command is shown next to it and can be changed (section 19). Every entry of a menu has a letter of its own (underlined when you hold **Alt**), so **Alt** and the letters reach every command. A command ends in "…" only when a window opens first and asks something before it acts; commands that only show something (**Print Preview**, **Project Statistics**, **System Information**, and the like) have none. A command that cannot act is grayed in the menus; the right-click menu of a binder item leaves out **Convert to Folder**, **Convert to Text Document**, **Convert Sheet to Object** and **Merge** instead, when they cannot act.

Without an open project, the menus **Insert**, **Navigate**, **Project**, **Documents**, and **Format** are grayed out, and so are the commands of the other menus that need a text or a binder (Find, Zoom, the editor layout, Focus Binder ...). What works without a project: creating, opening, and importing projects, converting files, installing updates and add-ons, the options, themes and layouts, the writing tools that need no project, and Help.

### The panes by the window's shape

The window arranges the binder, the editor, and the inspector by its shape, and changes by itself when the shape changes (you drag the window taller than wide, or you turn a tablet). A square window counts as wide.

- **Wide window** (wider than tall, or square): three columns. Choose their order under **View > Layout > Wide window**: any of the six orders of binder, editor, and inspector. The widths are set by the lines between the columns.
- **Upright window** (taller than wide): two rows below the toolbars. One row is the editor, in the full width of the window; the other holds the binder and the inspector beside each other. Under **View > Layout > Upright window**, **Editor in the Middle** puts the editor's row above the other one, **Editor at the Bottom** below it; **Binder Left** and **Binder Right** choose the side of the binder (the inspector takes the other). The heights of the two rows and the widths of the binder and the inspector are set by the lines between them.
- A hidden binder or inspector leaves its room to the other one in the upright row, at full width; with both hidden, the editor has the whole window. Two editors (**View > Split Editor**) stay inside the editor's place.
- **View > Layout > Reset Layout** puts the shape the window has now back to its start values: binder, editor, inspector in a wide window; the editor in the middle and the binder left in an upright one.

Both groups are always in the menu; each takes effect when the window has that shape, and each shape comes back as you left it (places and sizes). The choices belong to this computer or tablet and are kept in the program's settings, never in a project: a project that you share between computers keeps each device's arrangement, and nothing about it is written into the project's files.

### Layouts

A layout remembers how the window is arranged: whether binder, collections, inspector, toolbar, and format bar are shown, how wide the columns are, how the editor is split, which view each editor uses, and which editor the binder loads into. It says nothing about documents, so every layout works in every project.

Choose a layout under **View > Layout** or from the **View** button of the toolbar. Seven layouts are built in:

| Layout | Arrangement |
|--------|-------------|
| **Default** | Binder, one editor, inspector |
| **Binder and Editor** | Binder and text, no inspector |
| **Editor Only** | Just the text with the two bars |
| **Outliner and Editor** | Outliner on the left, text on the right. The binder loads groups into the outliner; a click on a row opens that document on the right |
| **Corkboard and Editor** | Corkboard above, text below, connected in the same way |
| **Two Editors** | Two texts side by side |
| **Planning** | Binder, corkboard, and the inspector with synopsis and notes |

**View > Layout > Save Current Layout** stores the window as it is now under a name of your choice; tick "Also remember the size of the window" if the layout should resize the window. **Manage Layouts** shows all layouts with a small picture and lets you use, update (replace with the current window), rename, delete, export, and import your own layouts. Built-in layouts cannot be changed; save a changed window under a new name instead. Every layout can have a keyboard shortcut (section 19, group "Layouts").

### The small interface

For a small screen, or for writing without a keyboard, the **small interface** gives the text the whole window and puts a few round buttons at its edge: in an upright window as a row at the bottom, in a wide window as a column at the right edge. Switch it on and off with **View > Small Interface** (a check item) or with **Ctrl+Alt+S**. The menu bar is hidden then: press **Alt** and release it to open the menu button's menu, or press **Alt** with the letter of a menu (for example **Alt+V** for View) to open that menu at the button. An Alt letter that no command uses types nothing into the text. It is off when you start the program, and only you switch it; **View > Profiles** keeps it like any other setting, so a profile can start in the small interface.

The buttons, from the first: **Menu** (every menu of the menu bar, and **Switch to the Full Interface**), **New Text** (a new document), **Bold**, **Italic**, **Style** (the paragraph styles of the project), **Binder**, **Labels and Icons** (the label and the icon of the selected documents), **Record Only** and **Notes**. The buttons are round, use the colors of your theme, take the size of your toolbar setting (View > Toolbars > Toolbar Size) and are never less than 9 mm wide and high on your screen. The keyboard still works: the buttons can be reached with the Tab key, and the shortcuts of the commands work as before.

- **Binder and Notes** open as panels that slide in over the text: in a wide window from the left (the binder) and from the right (the notes), taking a good part of the width; in an upright window as a sheet over the whole text area. One panel is open at a time. The binder panel is the binder itself (collections, search, the buttons below it), the notes panel is the inspector with its tabs, opened at the document notes. **Close**, **Esc**, or the button again closes a panel; in an upright window, choosing a document in the binder sheet closes it, so that the text shows.
- **Record Only** starts and stops a recording without writing its text (the text can be written later with **Transcribe** in the transcriptions list). It needs **Speech Transcription**; while that part is switched off or missing, the button is grayed and its tool tip says why.
- There is no button for snapshots, the toolbars are hidden, and so is the menu bar while the small interface runs. **Show Binder**, **Show Inspector**, **Layout** and **Toolbars** in the View menu are grayed meanwhile.

Switching the small interface off gives back the full interface as it was: the toolbars and their places, the menu bar, the widths and heights of the binder, the editor and the inspector, and whether the binder and the inspector were shown.

### Full screen

**View > Full Screen** (**Ctrl+Shift+F11**) gives the window the whole screen, without the system's taskbar and (since 0.106.0) without the menu bar. The toolbars and the panes stay as they are. A button at the bottom left, **☰ Menus**, shows only in full screen: it opens all menus of the menu bar in one list, with **Leave Full Screen** at its end. The shortcuts of the commands work as before. **Esc** leaves full screen whenever nothing else takes it: an open menu, list or window, a field you type into, and focus mode come first. **Ctrl+Shift+F11** again, or **View > Full Screen**, leaves it too. **F11** is focus mode, as before (section 12).

When you close the program in full screen, it starts in full screen again; **File > Options > General > Startup** has the switch (**Start in full screen when the program was closed in full screen**, on at first).

### The toolbars and their places

Since 0.91 the window has eight toolbars in two rows (ten since 0.95, with two that are off at first). The first row holds **Main** (View, new text, new folder, trash, Undo, Redo), **Themes** (the theme button, off at first), **Profiles** (the profile in use and a menu to switch it, off at first; since 0.95), **Search** (the search button, the quick search field, the view modes) and **Tools** (bookmarks, Quick Reference, **Comments and Footnotes** (a click adds a comment; its arrow has footnotes, inline footnotes and annotations), **Picture**, Compile, Focus Mode, the inspector). The second row holds **Style and Font**, **Character and Alignment**, **Paragraph and Insert** (lists, spacing, indents and **Show Invisibles**), the **icon bar**, **Labels** (one button per label color of the open project and **No Label**; since 0.95) and **Status** (a list of the project's statuses for the selected documents, with **Edit...**; since 0.103.1). Since 0.103.1 Labels and Status take the place of the inspector's Label and Status boxes: both show at first, and once for those who had them off. The buttons of **Speech Transcription** and **Translation Helper** are no longer on a toolbar (they are in **Edit > Writing Tools** and in **Customize Toolbars**), nor is the icon bar's **Default Icon** (**Reset Icon to Default** is in the icon menus); a toolbar you arranged yourself was changed once in the same way, and the rest of it stayed. The icon bar, Labels and Status show no title word in front of their buttons: point at a bar's free space to see its name (for Labels, the title your project gives its labels), and at a button to see what it does.

- **Moving a toolbar.** Every toolbar has a grip at its front (two columns of dots; the pointer turns into a cross with arrows over it). Drag the grip, and the toolbar goes where you take it:
  - **Along its row.** While the pointer stays between the middles of the two neighboring toolbars, the toolbar follows it at once. The free space before a toolbar is as wide as you make it. Moving right, the toolbar first takes the free space after it; when it reaches the next toolbar it pushes that one along, as far as the toolbars after it can stand together at the row's end. Moving left, it stops where the toolbar before it ends, and the toolbars after it stay where they are (drag them up to it if you want them together again). The first toolbar of a row stays at the window's edge.
  - **To another place in the order.** Take the pointer past the middle of a neighboring toolbar, or onto any other toolbar of the row. The toolbar stays where it is for the moment, and a line in the highlight color shows where it will stand; release the mouse button to put it there. So any order is possible, also for the first and the last toolbar of a row.
  - **Into another row.** Take the pointer into the other row: the line shows the place there. Any toolbar can stand in any row, a format toolbar beside the main toolbar or the search toolbar among the format toolbars.
  - **Into a row of its own, or to the bottom edge.** Take the pointer just under the toolbar rows (a line across the window appears) to open a new row, or onto the bottom edge of the window to put the toolbar there. The bottom edge takes toolbars side by side and in rows, like the top.
  - **To the left or right edge (since 0.105.0).** Take the pointer just inside the left or right edge of the window's middle part (a line down the window appears): the toolbar stands upright there, in a column of its own beside the binder or the inspector. A column takes several toolbars one under the other; drag one onto another column's toolbar to put it in that column.
  - **To a side of a pane (since 0.106.0).** The binder, the editor, and the inspector each have a place at their left and at their right side. Take the pointer just inside a pane's left or right edge (a line shows): the toolbar stands upright there. A toolbar you put beside the binder or the inspector makes that pane wider by its own width (the editor gives the room), so the list keeps its width; taken away again, the width goes back (since 0.106.2). Such a toolbar belongs to its pane: it goes where the pane goes when you change the order of the panes or the window's shape (**View > Layout**), and it is hidden while the pane is switched off (also in the small interface) and comes back with the pane; **View > Toolbars** still lists it. A side without a toolbar takes no room.
  - **Upright, where you put it (since 0.106.0).** At the window's edges and at the sides of the panes, every toolbar stands where you release it: its top is where the line showed, with free space above it if you like, and the other toolbars of the column stay where they are (one that would be covered moves down just enough). In a window too short for a toolbar, it moves up as far as needed; it is back in its place when the window is taller again.
  - **Turned boxes (since 0.106.0).** A box that is wider than an upright toolbar turns with it: **Status**, **Style**, **Font**, the line spacing and the **Profiles** button show their value written from top to bottom on a narrow button, and a click opens the same list; the **quick search** field and the **font size** become a small button that opens the field in a popup beside it. In a row they are boxes again.
  - The right-click menu of a toolbar does the same without a drag: **Place This Toolbar** with **At the Top**, **At the Left Edge**, **At the Right Edge**, **At the Bottom**, and the six sides of the panes (**At the Binder's Left Side** ... **At the Inspector's Right Side**; grayed while that pane is switched off). While you point at a pane's side in that menu, the line runs around that pane, as during a drag (since 0.106.2).
  - **Esc**, or a release where no line shows (in the middle of the window, for example), leaves everything as it was.

  The toolbars after the old place close up, and free space that was in front of the toolbar stays in its row; at its new place the toolbar stands straight after the toolbar before it, and you can pull it further right from there. In a window too narrow for the free space you left, the space shrinks first; when a row's toolbars still do not fit (a window of 1280 pixels or less), the row goes on in a row of its own below it, so that no toolbar folds its buttons behind a "»" button, and it joins the row before again when the window is wide enough (since 0.106.2). These extra rows only show: the places you chose stay as they are, until you drag a toolbar in such a row, which keeps the rows as they show. A toolbar that is switched off keeps its place. A toolbar cannot float as a window of its own. {{APP}} remembers the rows, the columns, the order and the spaces (and since 0.106.0 the sides of the panes and where each upright toolbar stands) **for each computer** (since 0.105.0): a profile that you use on two computers keeps the places of each, so a wide screen and a laptop can have toolbars in different places.
- **Switching a toolbar off.** **View > Toolbars** has a switch for each toolbar; the same list comes with a right-click on a toolbar or on the free space beside the toolbars. The list is in groups: **Show Toolbar** with the bars of the first row, **Show Format Bar** with the three format toolbars, then **Icon Bar** and **Labels**, **Reset Toolbar Places**, and the two commands that customize. **Show Toolbar** and **Show Format Bar** switch a whole row as before (the four bars of the first row, the three format toolbars), and the layouts use these two; the switch of a single bar is off limits while its row is switched off.
- **View > Toolbars > Reset Toolbar Places** puts all toolbars back into their standard places (the two rows in their standard order, nothing at the bottom edge or at the sides) and closes the spaces between them.

### Toolbars of your own

**View > Toolbars > Customize Toolbars** (or a right-click on a bar) opens a window with two lists: the available commands on the left, the contents of the bar on the right. Choose the toolbar at the top.

- Add a command with the arrow button or a double-click. Every command of the menus is available, also those of writing tools (Edit > Writing Tools); the search field above the list finds it.
- Remove a button with the other arrow or a double-click, and move it with the up and down buttons or by dragging.
- **Separator** and **Flexible Space** can be used as often as you like. A flexible space pushes what follows to the right; two of them center what stands between them.
- Some entries are more than one command: **View**, **Add**, **Search**, the **Quick Search field**, **View Mode**, **Project Bookmarks**, **Comments and Footnotes**, **Layouts**, and **Themes** (the theme button with its menu) for the four toolbars of the first row; the style, font, size, and line spacing lists and the four paragraph buttons for the three format toolbars. Such a control exists once: added to a toolbar, it moves there from the toolbar that had it. A control of the first row cannot go onto a format toolbar, nor the other way round.
- Below the lists you choose the size of all toolbars (Small, Normal, or Large; see below) and whether the toolbars of the first row show text beside or under the icons.
- **Reset** puts the buttons the program came with back into the bar (it asks nothing; **Apply** or **OK** makes it count).

**The size of the toolbars.** **View > Toolbars > Toolbar Size** (also in the right-click menu of every bar, and in Customize Toolbars) sets one size for all bars at once: the main toolbars, the format bars, the icon bar, and the Labels and Profiles bars. **Small** has icons of 16 pixels, **Normal** 22, and **Large** 32. The lists and fields on the bars (style, font, size, line spacing, quick search, themes) grow and shrink with it, so that the bars of a row keep one height. The size of your system's display scaling comes on top. The size belongs to the profile in use (see Profiles) and is kept when you quit.

If a bar holds more than fits into the window, an arrow at its end opens the rest. A toolbar left without any button is switched off; switched on again under **View > Toolbars**, it has its standard set. A toolbar you arranged in a version before 0.91 was split over the new toolbars: every button went to the toolbar that holds it in the standard sets, and what you had taken off stays off.

### The icon bar

The **icon bar** holds up to ten document icons you use often. A click on one of them gives that icon to the selected documents and folders (in the binder, or in the corkboard or outliner you are working in); the **↺** button after them gives them their standard icon back, and the last button chooses the icons of the bar. Show or hide the bar with **View > Toolbars > Icon Bar**.

**View > Toolbars > Choose Icons for the Icon Bar…** (also in the right-click menu of the bar) opens a window with all icons on the left, including your own project icons, and the icons of the bar on the right. Add with **Add →** or a double-click, remove with **← Remove** or a double-click, and change the order with **Up** and **Down**. **Standard Set** puts back the standard set of the profile in use: the program's ten icons (Green Book, Proofread, Ticked, Unticked, Question Mark, Red Flag, Yellow Notepad, Character Sheet, Location Sheet, Warning) until you save your own. **Save as Standard Set** (since 0.106.0) makes the icons on the right the profile's own standard set at once: **Standard Set** gives them back from then on, and the bar shows them while you have chosen no other icons. The set belongs to the profile (it goes with an exported profile, and another profile has its own or the program's); **File > Options > Defaults** keeps it, like the icons of the bar. The built-in profile **Shelin's** has its own set: Green Book, Blue Book, Proofread, Ticked, Unticked, White Notepad, Thought Bubble, Cog, Question Mark, Warning (a Shelin's profile already on your computer stays as it is).

---

## 3. The binder

Every project has three special folders:

- **Draft** (in some templates *Manuscript*): everything that will become your book. Only what is inside the Draft is compiled.
- **Research**: notes, character sheets, pictures, PDFs, and anything else you collect.
- **Trash**: deleted items wait here until you choose **Project > Empty Trash**. Its question, like every question before something that cannot be undone, names the step on its button and has **Cancel** as the default, so the Enter key never deletes anything (0.70).

### Working with items

- **New document**: **Ctrl+N** (or the ➕ button). It is added below the selected item. A document called "Untitled" (or without a title) takes the first line of its text as its title as soon as you write: at most 60 characters, cut at a word, without inline annotations, inline footnotes, and pictures. The title follows the first line until you rename the document yourself; a document whose text you delete is "Untitled" again. "Untitled" documents that already have text get their name when the project opens. The title is an ordinary title: it is saved, compiled (when titles are compiled, a first line that is a heading appears twice), and written into Scrivener projects.
- **New folder**: **Alt+Shift+N**.
- **Rename**: **F2**, or double-click slowly on the title.
- **Move**: drag items with the mouse, or use **Ctrl+Alt+Arrow keys**: Up and Down move within the folder; Left moves out of the folder; Right moves into the item above. Dropped *between* two items, a document goes there; dropped *onto* an item, it becomes its subdocument. If you nest documents by accident, switch off dropping onto text documents under **File > Options > Behaviors** (folders always take drops).
- **Undo in the binder (0.109.0).** While the binder has the keyboard, **Edit > Undo** and **Redo** (**Ctrl+Z**, **Ctrl+Shift+Z**) take back and redo **New Text**, **New Folder**, **Duplicate**, **Split** (**Ctrl+K**), the Move commands and items dragged in the binder, as well as **Group** and **Sheet to Object**. Undoing a new or duplicated document puts it into the Trash, so whatever you wrote into it meanwhile is still there; undoing **Split** gives the first document its whole text again and puts the second into the Trash.
- **Open or close a whole branch**: hold **Alt** and click the arrow of a folder or group.
- **Delete**: press **Delete**. The item goes to the Trash; a corkboard or outliner that showed it as one of several chosen documents lets it go at once (0.94.0).
- **Duplicate**: **Ctrl+D**.
- **Split and merge**: **Documents > Split > At Selection** (**Ctrl+K**) cuts the document at the cursor into two; it does not work inside a table or a picture's caption (put the cursor before or after it). **Documents > Merge** (**Ctrl+Shift+M**) joins the selected documents into the first one, with their synopses, keywords, and notes; the others go to the Trash.
- **Change the icon**: right-click > **Change Icon** (or **Documents > Change Icon**), or the icon bar (section 2). See "Icons" below.

**Right-click.** On a document, the right-click menu has the commands for the selected documents (rename, duplicate, move to the Trash, snapshots, label, status, and more). On the empty space below the documents it offers only what makes something new: **New Text**, **New Folder**, **New From Template**, and the binder's **Appearance**.

A document can have subdocuments, just like a folder. Folders and documents behave the same way; folders simply look different and open as a corkboard by default.

**The binder's keys (0.94.0).** With the keyboard in the binder, **Return** opens the selected document in the editor and puts the keyboard there (as a file manager does), and the arrow keys move through the list. **Space** is part of typing a name: type the first letters of a title, spaces too ("Chapter t"), and the selection jumps to the first title that begins so. The entry **View > Quick-Add Keys in the Binder** is off at first (also after an update). Switched on, the binder has the quick-add keys: **Return** makes a new empty document below the selected one and **Space** opens the selected documents as Quick Reference panels (and in the list of a collection or a search).

A click in the binder loads the document into the editor. After **Back**, a document link, or with a locked editor, the editor can show another document than the one selected in the binder: a **gray bar** then marks the editor's document in the binder. **Navigate > Reveal in Binder** (**Ctrl+Shift+R**) selects it.

**Narrow binder, deep folders.** Each level of folders is indented by 12 px (half of what it used to be; change it under **File > Options > Appearance > Binder > Binder items extra indent**). When titles are longer than the binder is wide, a scroll bar appears at the bottom of the binder, so you can read the end of long titles without widening the binder.

### Icons

**Documents > Change Icon** (also in the right-click menu of the binder, the corkboard, and the outliner) is built like the icon menu of Scrivener 3 for Windows:

- **Reset Icon to Default**: the standard icon of a document, folder, or file comes back.
- **Icon From Text…**: makes an icon of up to three characters (for example *PR*, *Ch1*, or *A*). Choose the color of the box, of the letters, and of the border; the small picture shows the result. The icon is kept in the project and given to the selected documents at once.
- **Manage Icons…**: the icons of this project. **Add Picture…** turns pictures (PNG, SVG, JPEG and others) into icons, **From Text…** is the same as above, **Rename…** and **Delete** change the list (documents with a deleted icon get their standard icon back), **Use for Selected Documents** gives the chosen icon to the selected documents. The icons are stored in the project (folder *icons*), so they travel with it.
- **Recent**: the last five icons you chose.
- **Book**, **Characters**, **Flag**, **Locations**, **Notes**, **To Do**, **TV**, **Way-Station**: submenus with the icons of each group in several colors (for example Blue, Green, Red, and Yellow Book; seven flags; five notepads; Ticked and Unticked, Pass, Fail, and Unclear in To Do).
- Then the single icons: Back Matter, Blackboard, Calendar, Clapper Board, Clock, Cog, Eye, Figures and Graphs, Filing Cabinet, Front Matter, Information, Lectern, Light Bulb, Magnifying Glass, Music, Musical Notes, Outline, Pencil, Proofread, Question Mark, Reviewer Comments, Scissors, Speech Bubble, Speech Marks, Statistics, Sync Folder, Tables, Test Tube, Thought Bubble, and Warning.
- **Project Icons**: your own icons (when the project has some), and **More Icons (Desktop)**: the icons of the desktop theme that earlier versions offered.

**Label color in icons.** The white parts of many icons (the pages of a notepad, the cloth of a white flag, the paper of a sheet, the box of an icon made from text) take on the label color of the document. Switch this on or off with **View > Use Label Color In > Icons** (or **File > Options > Appearance > Binder**).

**Icons and Scrivener.** {{APP}}'s icons are drawn anew, but every one of them carries the name of the Scrivener icon it stands for. A project in Scrivener format (section 14) keeps these names, so Scrivener shows its own icon for them; icons made in Scrivener come back here as the matching icon. Your own icons go into the *Icons* folder of the *.scriv*. An icon this program has no picture for keeps its name and is shown as the nearest icon here.

### Labels, status, and "Include in Compile"

Right-click an item to set its **label** (a color, for example for the point-of-view character) and its **status** (for example *First Draft* or *Done*). Change the lists under **Project > Project Settings**.

A document or folder with a label shows its color in the inspector as well: the synopsis card and the document notes take a light tint of the label color (15 % of its saturation), so you see at a glance which label the item has. Items without a label, or with a gray one, keep the normal card color.

The **Labels** toolbar (**View > Toolbars > Labels**, off at first) shows all label colors of the open project next to each other, with a button for no label. A click sets the label of the selected documents at once, as **Documents > Label** does; each color's tool tip names the label. The labels a new project starts with are set under **File > Options > Appearance > Standard Colors**.

Items with **Include in Compile** switched off stay in the Draft but are left out when you compile.

### Collections

Collections are extra lists of documents, for example "Needs research" or "Scenes with Anna". Show them with the **Collections** button. Use the ➕ button above the binder to create a collection from the selected documents, or right-click documents and choose **Add to Collection**. Removing a document from a collection does not delete it. Saved searches (section 9) are also collections; they update themselves.

- **Add documents** by dragging them from the binder (or from an editor's header icon, a corkboard, an outliner) onto the tab of the collection.
- **Inside the list** of a collection, drag documents into the order you like (the binder order does not change), drop documents in at a place, and press **Delete** to take the selected documents out of the collection. Search collections cannot be changed this way.
- **Drag the tabs** to put the collections into another order.
- Documents in the list can be dragged like those in the binder, and **Space** opens the selected ones as Quick Reference panels.

---

## 4. Writing

### Text formatting

| Action | Shortcut |
|--------|----------|
| Bold / italic / underline | Ctrl+B / Ctrl+I / Ctrl+U |
| Highlight | Ctrl+Shift+H |
| Superscript / subscript | Ctrl+Shift++ / Ctrl+= (German layout: Ctrl+Shift+D for subscript, see "Shortcuts and the keyboard layout" below) |
| Align left / center / right | Ctrl+{ / Ctrl+\| / Ctrl+} (German layout: Alt+Shift+L / Alt+Shift+E / Alt+Shift+R) |
| Fonts window | Ctrl+T |
| Font size bigger / smaller | Ctrl+> / Ctrl+< |
| Paragraph window | Ctrl+Alt+P |
| Copy formatting / paste formatting | Ctrl+Alt+C / Ctrl+Alt+V |
| Zoom in / zoom out / reset zoom | Ctrl++ / Ctrl+- / Ctrl+0 |
| Zoom the area under the mouse | Ctrl+mouse wheel |
| Show or hide the ruler | Ctrl+Alt+R |
| Paste without formatting | Ctrl+Shift+V |
| Paste with formatting (from other programs) | Ctrl+Alt+Shift+V |
| Undo / redo | Ctrl+Z / Ctrl+Shift+Z (see "Undo and redo" below) |

Bold, italic, superscript and the like work on the selection. Without a selection, inside a word they change the whole word; at the end of a word (or with nothing around the cursor) they change what you type next: type "H", press Ctrl+=, type "2", press Ctrl+= again and type "O" for H₂O.

**Styles** (Heading 1–6, Title, Subtitle, Block Quote, and your own) are chosen from the list at the left of the format bar. Styles tell Compile what a paragraph is, so use them instead of making text large and bold by hand. See "Styles" below.

**What the format bar shows.** The bar shows the text as you see it, for all of the selection. **Bold**, **Italic**, **Underline**, **Strikethrough**, superscript, and subscript are on when all selected text looks so, also when its style makes it so (the bold of a heading). A click switches what you see: **Bold** on a bold heading makes it not bold, and it stays not bold when the project is saved and opened again. The font, the size, the line spacing, the alignment buttons, and the style list show the selection as well; when the selection holds two fonts, two sizes, two alignments, or paragraphs of two styles, that field stays empty (no alignment button is on). A size typed into the empty field gives all of the selection that size.

**Lists**: use the list buttons, or type "- " or "1. " at the start of a paragraph.

**Smart typography**: straight quotes become curly quotes, and two hyphens become an em dash as you type. Switch this off under **File > Options > Editing**.

**Revision mode** (**Format > Revision Mode**): everything you type is colored with one of five revision colors, so you can see what changed in an edit round. Choose **Off** to stop.

**Spacing and indents in the format bar.** Four buttons after the list buttons set the paragraphs that hold the cursor or the selection: the **space before** and the **space after** the paragraph (0, 3, 6, 9, 12, or 18 pt), the **indent of the first line**, and the **indent of the whole paragraph** (in centimeters or inches, as the ruler shows them). The value of the paragraph at the cursor is ticked; **Other...** asks for any value. **Edit > Undo** takes a change back. A format bar you arranged yourself gets the four buttons once, after the list buttons; **View > Toolbars > Customize Toolbars** moves or removes them.

**Undo and redo.** **Edit > Undo** and **Edit > Redo** work in the text field that has the keyboard (the editor, the synopsis, the notes, a title) and say what they will take back: "Undo Typing", "Undo Paste", "Undo Bold", "Redo Delete". With the keyboard elsewhere, for example in the binder, they are grayed out: moving documents to the Trash, emptying the Trash, and deleting snapshots cannot be undone this way (a document in the Trash comes back by dragging it out; see section 11 for snapshots). The arrow beside the **Undo** and **Redo** buttons of the toolbar lists the steps, the next one first; choosing one takes back (or brings back) that step and every step before it in the list. Each command of the Format menu is one step.

**Text color and highlight in the format bar.** The two buttons with a colored bar (a pen for highlighting, a letter *T* for the text color) work like those of Scrivener and Word: a click applies the color shown in the bar to the selected text, or, without a selection, to what you type next. Rest the mouse on a button for a moment and a small window with **red, blue, yellow, green, white, and black** opens below it, plus **No Highlight** (or **Automatic** for the text color) and **…** for any other color. A click on a color applies it and makes it the color of the button, which keeps it for the next click (also after a restart). A highlight is drawn exactly in the color you picked, on a light and on a dark page alike. Where the text on it would be hard to read (below a contrast of 4.5 : 1), the text is shown dark or light on the screen only; its stored color, and the highlight in saved and compiled files, stay as picked.

### Fonts

All text of a project has one look: the **default formatting** (see below). On top of it you can give any piece of text a font of its own.

- **Format bar**: the font list and the size field change the selected text at once. Without a selection they change the **whole paragraph** that holds the cursor (and what you type next there). The arrows of the size field change the text with each click; a size you type takes effect with **Enter**. The format bar, the Format menu and their shortcuts act on the text the cursor was in last: an editor, the notes in the inspector, the bookmarked text in the inspector, or a long text field of an object (there: bold, italic, underline, strikethrough, text color, and highlight). A click in the size field does not change that.
- After a change in the format bar, a bar above the editor offers the same for the whole project: in a paragraph with a style (a heading, for example) **Change the Style “Heading 1”** gives the style the new font or size, and all text of that style in every document follows; in a paragraph without a style **Use for All Text** makes it the project font or size (see "Default formatting" below). Click **×**, or simply go on writing elsewhere, to keep the change where it is. Every document that changes gets a snapshot first.
- **Format > Font > Show Fonts…** (**Ctrl+T**) opens the fonts window: font, typeface (light, regular, bold, italic, and whatever else the font offers), size, underline, strikethrough, capitals (small capitals or all capitals), letter spacing in percent, and text color. Only what you change in the window is applied, so a selection with bold and plain words keeps them. **Project Font** takes the text back to the font, size, and color of the project.
- **Bold, Italic, Underline, Strikethrough**: a button is on when *all* of the selected text has that format, however you selected it (also from right to left). A selection that is only partly bold shows Bold off, and **Bold** then makes all of it bold; a second click makes all of it plain. In the fonts window, a typeface you choose is likewise set for the whole selection.
- **Format > Font > Bigger / Smaller** (**Ctrl+>** / **Ctrl+<**) change the size by one point; every part of the selection keeps its own size and grows or shrinks.
- **Format > Font > Text Color…** and **Automatic Text Color**.

Choosing the project's own font or size is stored as "no font of its own": such text follows the project when you change the default formatting later.

**Fonts with several designs.** Some fonts keep several designs of one typeface under one name: Sitka of Windows 11, for example, holds the optical sizes Small, Text, Subheading, Heading, Display, and Banner (each drawn for its own range of sizes, the larger ones narrower and with smaller lowercase letters), and some fonts hold condensed or wide versions in the same way. {{APP}} lists each design as a font of its own (for example **Sitka Small**, **Sitka Text**, **Sitka Banner**), with only that design's typefaces, so that bold and italic stay within the design you chose; before 0.40.1, bold text could come out in another design and look smaller and narrower. The font files are not changed. The font with the original name keeps its own design, so text set in it earlier keeps its look.

**Installing fonts.** **Format > Font** has the commands for fonts that are not on your computer yet:

- **Install Font Files…**: choose font files (TTF, OTF, TTC, PFB, WOFF, or a ZIP file that holds them). They are copied into your own font folder (*~/.local/share/fonts*), and the font lists of {{APP}} know them at once; other programs see them after their next start. No password is needed, and the fonts are for your user only.
- **Open Font Folder**: opens that folder in the file manager; fonts you put there yourself are found after **Reload Font List**.
- **Open Font Manager of the Desktop**: opens KDE's font manager (System Settings > Text & Fonts > Font Management) or the font program of another desktop, where you can also install fonts for all users and remove fonts.
- **Reload Font List**: looks for new fonts and names them.

**Fonts that are missing on this computer** (0.111.0). Text whose font is not on this computer is shown in another font, so its lines and pages look different. The text itself keeps its font: the font lists show its name with "(missing)", what you type inside it gets the same font, and what is saved names it as before. Once the font is there (you install it, or it comes with Live Sync, see section 21), the text is shown in it at once. The fonts window keeps the weight of such a text too ("Weight 600", for example) until you choose another one.

### Paragraph formatting

**Format > Paragraph > Paragraph…** (**Ctrl+Alt+P**) sets, for the paragraphs that hold the cursor or the selection: alignment, left and right indent, first line indent (a negative value gives a hanging indent), space before and after, line spacing (a multiple of the line height, an exact height, or a minimum height), and tab stops (left, centered, right, decimal point). Only what you change is applied. **Reset to Default** removes the formatting you set by hand; the paragraph follows its style and the project again.

Quick ways: the alignment buttons, the line spacing list in the format bar, **Format > Paragraph > Line Spacing**, and **Increase Indent / Decrease Indent**.

Applying a paragraph style replaces the formatting set by hand in the paragraphs it reaches: indents, spacing, alignment and tab stops, and the fonts, sizes, colors, letter spacing and capitals of the text in them. Bold, italics, underlining, strikethrough, highlights and character styles stay. Select text across several paragraphs to give all of them the style, the whole of each paragraph; a selection that ends right at the start of a paragraph (for example after **Shift+Down**) leaves that paragraph alone.

**Format > Copy Formatting** (**Ctrl+Alt+C**) remembers the font and paragraph formatting at the cursor; **Apply Copied Formatting** (**Ctrl+Alt+V**) applies it to the selection, or to the whole paragraph when nothing is selected.

**Enter** starts a new paragraph with the same formatting, also on an empty line and as often as you press it; with text selected, it replaces the selection. Three cases differ: at the end of a paragraph whose style names another style for the next paragraph (after a heading comes body text), on an empty item of a list, which ends the list, and in a script (see "Scriptwriting"). **Shift+Enter** is a line break inside the paragraph.

### Invisible characters

**View > Text Editing > Show Invisibles** (also the ¶ button of the toolbar) shows the characters you do not see: a dot for each space, an arrow for a tab, a small circle for a no-break space, a bent arrow for a line break (**Shift+Enter**) and ¶ at the end of each paragraph. They are drawn on the screen only, in the main text of every editor; they are never part of the text, a print or the compile. The choice is kept. Their color is the text's, faded into the paper; a color of their own is set under **File > Options > Appearance > Textual Marks** (or right-click the text > **Appearance**), and it belongs to the project's look like the paper and the text (focus mode keeps the faded text color).

### The ruler

**View > Text Editing > Show Ruler** (**Ctrl+Alt+R**) shows a ruler above the text. It belongs to the paragraph that holds the cursor. The switch for the format bar, **Show Format Bar**, is in **View > Toolbars**.

- The marker at the top is the **first line indent**, the markers at the bottom are the **left indent** and the **right indent**. Drag them. The left indent takes the first line with it.
- **Click** in the lower half of the ruler to add a tab stop. Drag a tab stop to move it; drag it up or down off the ruler to remove it. **Right-click** a tab stop to make it left, centered, right, or decimal.
- Markers snap to quarters of a centimeter (sixteenths of an inch); hold **Shift** to place them freely.
- **Double-click** the ruler for the paragraph window. The right-click menu switches between centimeters and inches (also under **File > Options > Editing**).

Tab stops are measured from the start of the paragraph's first line. Without tab stops of its own, a paragraph has a tab position every 2.1 cm.

The ruler shows real lengths. Zoom enlarges the letters on screen but not indents and tab stops, so compare distances at 100 %.

### Default formatting

- **This project**: **Project > Project Settings > Formatting** (also the sliders button in the format bar) sets font, size, line spacing, first line indent, space after paragraphs, and the alignment of the text of the whole project (four buttons: left, centered, right, justified). In the Styles Panel, **No Style** > **Redefine From Selection** takes these values from the paragraph at the cursor (see "Styles" below). **Apply** changes all documents at once and leaves the window open, so you can see the result behind it; **OK** does the same and closes the window. **Use Current** takes the values from the paragraph that holds the cursor.
  - With **Change text with a font, size or spacing of its own as well** (on by default), text that was formatted by hand or came with its own font from an import follows too, as long as it has the main font, size, and spacing of its document. What differs from the main text stays as it is: a larger heading line, a passage in another font, a paragraph without indent. Switch the box off to leave all text formatted by hand alone.
  - Every document that changes gets a snapshot first (inspector, snapshots tab, "Before the project formatting changed"), so you can go back. Script documents keep their own format.
- **New projects**: **File > Options > Editing > Formatting > Main text style for new projects**, with the same four alignment buttons and **Use Formatting in Current Editor**. Existing projects keep their formatting. The standard is 11.0 pt, line spacing 1.09, no first line indent, and 6 pt after paragraphs. Projects imported from Scrivener start with these values as well (with the font most used in the Scrivener project).
- **Back to the default**: select documents in the binder and choose **Documents > Convert > Text to Default Formatting…**. You decide whether fonts and colors, indents and spacing, alignment, and tab stops are removed. Bold, italics, styles, notes, and links always stay. A snapshot of each document is taken first (inspector, snapshots tab), so you can go back.

### Styles

A style saves formatting under a name. The text remembers the name, so when you change the style, all text that uses it changes with it, in the whole project.

There are two kinds:

- **Paragraph styles** apply to whole paragraphs. They hold paragraph formatting (alignment, indents, spacing, line spacing, tab stops) and, if you want, character formatting for the paragraph (font, size, bold, italics, color). In lists they are marked "¶", or "¶a" when they include character formatting.
- **Character styles** apply to the selected text, or to the word at the cursor. They hold character formatting only. They are marked "a".

Leave body text at **No Style**. It follows the project's default formatting, and Compile can give it any look. Use styles only for text that should look different from body text.

**Applying a style**: choose it in the list at the left of the format bar, under **Format > Style**, in the menu of a right-click on the text, or in the **Styles Panel** (**Format > Style > Styles Panel**), a small window that stays open next to the text; a double-click on a row applies the style. **No Style** removes a character style from the selection; where there is none, it removes the paragraph style. Windows and questions that the Styles Panel opens appear above the panel.

**The style list** of the format bar, of the right-click menu (**Style**) and of **Format > Style** (0.99.0; with more than ten styles a scrolling list, as in the format bar) shows the styles you choose, in the order you choose: **Customize Style List…** (at the bottom of the list, and under **Format > Style**) lists all entries; untick those you do not need, drag them into another order or use the arrows, and **All, in the Order of the Styles** brings back the full list. With more than ten entries the list shows ten and scrolls. Below it, always in view: **New Style From Selection…**, **Redefine Style From Selection…**, **Styles Panel**, and **Customize Style List…**. A style that is not in the list is still named in the format bar when the text uses it; **Format > Style** always lists all styles. The choice belongs to the project (a new style appears at the end of the list) and is part of the styles in project settings files.

**No Style is the main text style.** In the Styles Panel, right-click **No Style** (or select it and use the Redefine button) and choose **Redefine From Selection…**: the font, size, line spacing, first line indent, space after paragraphs, and alignment of the paragraph at the cursor become the project's main text style (the values of **Project > Project Settings > Formatting**). A question shows the values first. All text without a style in the whole project follows, also text with a font, size, or spacing of its own; styled text keeps what its style sets. Every document that changes gets a snapshot first.

**Creating a style**:

1. Format some text the way the style should look, and click into it or select some of it.
2. Choose **Format > Style > New Style From Selection…** (or the plus button of the Styles Panel).
3. Enter a name and choose what to save: all formatting (a paragraph style with character formatting), the paragraph formatting only, or the character attributes (a character style).
4. Decide whether the font and the font size are part of the style. Without them the style keeps the font of the text around it.
5. For paragraph styles, choose which style the next paragraph gets when you press Enter at the end.

A paragraph style stores only what differs from body text. Everything else keeps following the project's formatting, so a new default font reaches styled text as well.

**Changing a style**:

- **Format > Style > Redefine Style From Selection…** takes the formatting of the text at the cursor, as above. A paragraph style stays a paragraph style, a character style a character style.
- **Format > Style > Edit Style** (or the pencil button of the Styles Panel) opens a window with the name, **Font…**, **Paragraph…**, and the style of the following paragraph. A preview shows the result.

Afterwards {{APP}} goes through the whole project and updates the text, in open documents and in the files of the others. What the change touches (font, size, bold, italics, color, letter spacing, capitals, alignment, indents, spacing, line spacing, tab stops) reaches **all** text of the style, also where that text had a value of its own: set by hand, or brought along by an import (imported headings usually name their font, size, and spacing in every paragraph). Formatting the change does not touch stays as it is, for example a word colored by hand in a heading when only the heading's size changed. Every document that changes gets a snapshot first ("Before the style ... changed"). This cannot be undone with **Edit > Undo**; restore a snapshot, redefine the style again, or use **Reset to the Built-in Definition** in the Styles Panel for a built-in style.

**Renaming and deleting**: rename a style in **Edit Style**. The headings, Title, Subtitle, Block Quote, Centered, and Caption keep their names, because Compile and the Markdown files know them by name. When you delete a style (**Format > Style > Delete Style**), text that used it keeps its look as formatting set by hand.

**Other projects**: **Format > Style > Import Styles…** reads the styles of another project. **Use These Styles in New Projects** makes the styles of the open project the starting set of every new project; **File > Options > Editing** goes back to the built-in styles.

In the Styles Panel, the arrow buttons change the order of the styles in all lists.

### Markdown or RTF: how documents are stored

Each project stores its documents in one of two formats. You choose when you create or import a project, and you can switch later under **Project > Project Settings > Formatting**.

- **Markdown** (recommended): plain text files that any program can open, now and in fifty years. The look of the text comes from the default formatting. Fonts and paragraph formatting that you set by hand are written into the text as small markers, only where you used them (section 18); everything else stays plain.
- **RTF**: rich text files like a word processor. Every paragraph carries its complete formatting, so a change of the default formatting does not reach existing text.

Switching converts every document. From RTF to Markdown, fonts, colors, alignment, left and right indents, and tab stops are kept. Line spacing, first line indent, and paragraph spacing of text that came from other programs follow the project afterwards. Take a backup first (**File > Back Up > Back Up Now**).

Text pasted from other programs into a Markdown project takes the look of the text around it (bold, italics, and links stay). Text copied inside {{APP}} keeps its fonts. **Edit > Paste With Formatting** (**Ctrl+Alt+Shift+V**) keeps the look of text from a word processor or a web page as well: fonts, sizes, colors, and the alignment, indents and spacing of its paragraphs (the first pasted paragraph brings its paragraph formatting only into an empty paragraph). **Edit > Paste and Match Style** (**Ctrl+Shift+V**) does the opposite and pastes plain text. The right-click menu of the text offers all three, one below the other: **Paste**, **Paste and Match Style**, and **Paste with Formatting**.

To convert a single file outside a project, use **File > Convert Markdown ⇄ RTF File…**.

### Comments and footnotes

- **Comment** (**Shift+F2**): select some text and add a comment. The text is highlighted and the comment appears in the inspector.
- **Footnote** (**Ctrl+Shift+F2**): select the word the footnote belongs to; write the footnote in the inspector.
- **Inline annotation** (**Ctrl+Shift+A**): a note written directly in the text, shown in color inside a bubble. Annotations are removed when you compile (unless you choose to export them as comments).
- **Inline footnote** (**Ctrl+Alt+F**): a footnote written directly in the text.

To change the color of an inline annotation, select it (**Edit > Select Annotation or Note** selects the whole note at the cursor) and choose a text color; the annotation keeps that color. **Format > Font > Automatic Text Color** gives it the usual red again. On a page whose color differs from the theme's (a light project opened in a dark theme, for example), an annotation's color is made readable against the page it stands on, on the screen only (since 0.105.0; before, it was measured against the theme's background).

Click a comment in the inspector to jump to it. Right-click it to change its color, convert it into another kind of note, or delete it.

A click on commented text opens the inspector with that comment. **Alt+click** opens the comment or footnote in a small window at the mouse instead, where you can read and change it without the inspector; click elsewhere or press **Esc** to close it.

### Sticky notes

Sticky notes sit at the left or right edge of the editor, beside your text: reminders, questions to yourself, things to check. You can never have too many sticky notes, so here you go.

- **A new note**: **Insert > Sticky Note...** (**Ctrl+Alt+J**) or the note button in the editor's header, between back and forward. A small note follows the pointer at the nearer edge; click where it should go. **Esc**, a right-click or a click outside the editor ends the placing. Then choose what the note belongs to:
  - **This document**: the note is there while this document is shown alone.
  - **The whole project**: the note is there beside every document of the project.
  - **The program (every project)**: the note is there in every project you open on this computer.
  - **A place in the text**: the note stays beside the line you clicked next to and follows it as you write. When the text around that place is gone, the note waits at the top of its edge; its tool tip says so.
- **Reading and writing**: rest the pointer on a note to open it; click into it to write. On a tablet, tap a note to open it and tap elsewhere to close it. The five colored squares give the note its color; the gear button changes what the note belongs to, its edge and its height; the bin deletes it.
- **View > Show Sticky Notes** hides all notes for a while and shows them again.
- **Window > Sticky Notes...** (or the list button beside the note button) lists the program's notes and the project's notes with where they are. Each has two buttons: **Go To** opens its document and shows the note (a note at a place in the text: at that place; a note of the project or the program: in the editor as it is), and **Delete** deletes it (the Delete key does the same).
- **Deleting** asks first. Tick **Do not ask again** in the question to delete without being asked; **Ask before a note is deleted** at the bottom of the list brings the question back.
- **Where they are kept**: the notes of a document, of the project and of a place in the text are part of the project. They move and are copied with it, are in its backups, go to the other devices with Live Sync, and are encrypted when the project is encrypted. A project in Scrivener format keeps them with the program's own data of that project, like its Objects. The program's notes are kept in the program's settings on this computer.
- Sticky notes are never compiled or exported.
- Sticky Notes is a part of the program: **Help > Add-ons and Updates > Add-on Manager** can switch it off. It takes over the notes of the earlier add-on Sticky Notes 1.2.1 once: the program's notes at the first start, the others when their project is opened from the place where the add-on knew it. That add-on is no longer loaded.

### Images and links

- **Insert > Picture From File…** puts a picture into the text; you can also drag a picture into the text or paste one. Right-click the picture and choose **Image Size…** to change how large it appears.
- **Insert > Link to Document…** (**Ctrl+L**) links the selected text to another document in the project. Clicking the link opens that document (in the other editor, the same editor, its copyholder, or a Quick Reference panel; see **File > Options > Behaviors**).
- **Insert > Insert Web Link…** links to a web page.
- Web and mail links (*http*, *https*, *mailto*) open at once. Any other target of a link, in a text, a mind map, a bookmark or an imported web page (a file, a folder, a network address, another program's kind of link), is shown in full first and opened only when you click **Open**; such links can come with a project, a web page or a Word file of someone else. For a file or folder on your computer the question names its kind (for example "plain text document (.txt)"), its whole name and its folder; a long name wraps, so its ending can be read, and a file that is not there is said to be missing. Links to programs, scripts, shortcuts and installers are never opened; open those yourself from your file manager if you trust them.

### Tables

**Insert > Table…** asks for the number of rows and columns and the design, and puts the table at the cursor. Inside a table, **Tab** goes to the next cell (in the last cell it adds a row) and **Shift+Tab** goes back. To leave a table with the keyboard, press **Ctrl+Return** (below the table) or **Down** in the last row (below it) or **Up** in the first row (above it); where a line more is in the cell, Up and Down first go through its lines. Where no paragraph is beside the table, {{APP}} makes an empty one there (one step for Undo). **Format > Table**, also in the right-click menu inside a table, has the rest:

- **Insert Row Above / Below**, **Insert Column Left / Right**.
- **Delete Rows** and **Delete Columns** (those of the selected cells, or of the cell with the cursor), **Delete Table**.
- **Merge Cells** joins the selected cells into one; **Split Cell** divides a merged cell again.
- **Cell Color…** gives the selected cells a background of their own; **Cell Color of the Design** takes it away again.
- **Table Properties…** changes the design.

**The design.** Five designs are ready-made: **Grid**, **Grid with a header row**, **Striped rows**, **Lines between the rows**, and **No lines**. Choose one and change what you like; the design is then **My own**:

- **Lines**: width (0: no lines), color, and **Only between the rows** (no lines at the sides).
- **Cells**: the space inside a cell, and the space between cells (0: neighboring cells share one line).
- **Header rows**: how many rows at the top are headings, with their color. Printing and compiling repeat them at the top of every page a long table goes on to. **Every other row** gets a color of its own if you choose one.
- **Place in the text**: the width (a share of the text width, or as wide as its contents), the column widths (all the same, or shares such as "30, 70"), the alignment, and where it stands: **On its own lines**, or **Left** or **Right** with the text flowing beside it.

Rows and columns you add later keep the design (the stripes go on). The text in table cells is not justified, also when the body text is (a narrow cell would spread its words); an alignment you give a paragraph in a cell stays. Tables are kept in both storage formats and in Scrivener format; tables in RTF files from other programs (for example a Word file saved as RTF) become tables as well.

### Pictures beside the text, captions, and descriptions

Right-click a picture and choose **Picture…** (or put the cursor next to it and choose **Format > Picture…**):

- **Width on screen**: the height follows; **Original Size** goes back to the picture's own size.
- **Position**: **In the line, like a letter** (as before), **Left** or **Right** with the text flowing around it, or **Centered on its own lines**.
- **Caption**: shown under the picture and compiled with it. A picture in the line has no caption; give it a position first.
- **Description**: what the picture shows, in a sentence or two. It is not shown in the text. E-books, Word files, and Markdown keep it with the picture (as its "alt text"), and screen readers read it to people who cannot see the picture.

The picture with its caption moves as one piece; type the caption under the picture like any other text (it has the style **Caption**).

### Find and replace

- **Ctrl+F** (**Edit > Find > Find**) opens the find bar above the text. It shows how many matches there are and highlights them; **F3** and **Shift+F3** go to the next and previous match. **Match case** and **Whole words** narrow the search.
- **Ctrl+H** adds the replace row: **Replace** changes the selected match and goes to the next one, **Replace All** changes every match in the text you see (one step for **Undo**). The new text takes over the formatting of the text it replaces, and comments stay attached.
- **Ctrl+E** (**Use Selection for Find**) puts the selected text into the find bar.
- In the combined text, find and replace work through all the documents shown.
- While the keyboard is in a **copyholder**, Ctrl+F searches the copyholder's document.
- **Ctrl+Shift+F** searches the whole project, **Edit > Find > Project Replace** replaces in the whole project, and **Edit > Find > Find by Formatting** looks for highlights, comments, colors, and styles (all in section 9).
- On the corkboard and in the outliner, Ctrl+F opens the **filter bar** instead (section 5).

### Spelling

Misspelled words get a red wavy underline; right-click anywhere on the underlined word for suggestions or to add the word to your dictionary (also on words with an apostrophe, such as "Kayel's" or "D'Nersun": the menu always offers the whole word that is underlined). On a misspelled word the menu is short, so that it opens right at the mouse: the suggestions, **Add "..." to Dictionary**, **Ignore "..."**, and **More Commands** with everything the menu holds elsewhere (Cut, Copy, Paste, Style, comments, Appearance ...). A word you add counts from then on in every project on this computer. With several projects open, each in a window of its own, the other windows know it as soon as you go to them. A name counts with a straight and with a curly apostrophe alike, and in capitals (KAYEL); with an ending, such as "Kayel's", it is a word of its own. **Ignore "..."** lasts until you close the program and adds nothing to the dictionary. The program's own name and terms ({{APP}}, outliner, subdocument, copyholder) always count as correct. At the first start the spelling language follows the program's language when a dictionary for it is installed (the system's own variant first, such as Austrian German, then the language's main one, such as German of Germany; English outside the United States takes British spelling when it is there), else American English (since 0.104.0 on every system; before, Linux always began with American English, so a German welcome project showed every word marked). Choose the language under **File > Options > Corrections** (page Spelling): English and German, in each variant whose dictionary is on your computer (such as British or American English, German of Germany, Austria or Switzerland); there you also choose the underline (waves, dots, or a straight line), whether words with numbers ("Route66") are checked, and **View Personal Word List...** shows the words you added and removes the ones you added by mistake. The dictionaries come from your system (since 0.108.0 the program checks English and German only): on Ubuntu and Kubuntu, English is installed; for German install the package *hunspell-de-de* in Discover.

### Special insertions

The **Insert** menu also offers the current date and time, special characters (em dash, en dash, ellipsis, nonbreaking space, section sign, bullet), **auto numbers**, and **placeholders**, which Compile replaces (section 13).

### Corrections while typing

**File > Options > Corrections** sets what is corrected while you type. A word is corrected when you finish it, that is when you type a space, a Return, or a punctuation mark after it; **Ctrl+Z** right after takes back the correction alone.

- **Fix capitalization of sentences**: the first word of a sentence gets a capital letter (not after abbreviations such as "Dr." or "e.g."). **Capitalize "i"**: "i" and "i'm" become "I" and "I'm". Both are off at first.
- **Smart quotes** in the style you choose (“English”, „German“, »German«, «French», ”Swedish”); an apostrophe inside a word is always ’. Where the closing single mark is not the apostrophe (German ‚…‘, French ‹…›), a ' typed right after a word closes a single mark that is open in the paragraph; if you then go on typing letters ("geht's"), it becomes the apostrophe again. Two hyphens become an em dash (—); three periods can become one ellipsis character (off at first). In script mode these can be switched off.
- **Quote marks already in the project** (since 0.61.1): under **Smart quotes**, **Convert to Typographic Quotes…** turns the straight " and ' of the project into the marks of the style chosen beside **Use smart quotes**, and **Convert to Straight Quotes…** turns every typographic quote mark and apostrophe back into " and '. A window like Project Replace (section 9) opens: the direction and the style once more, where to convert (titles, text, notes, synopses, custom metadata, comments and footnotes), the scope (the entire project or the documents selected in the binder, the Trash only when you tick it), and a snapshot of every text before it changes (ticked at first). **Count** shows how many marks would change; **Convert** asks once more and does it. Formatting stays (a bold quote mark stays bold). A mark opens after nothing, a space, a bracket, a dash, or an opening mark, and closes otherwise; an apostrophe inside a word or before a number ('90s) becomes ’. A straight mark with a space on both sides stays as it is, and an apostrophe at the start of a word ('tis) becomes an opening mark: look at those afterwards. Find and Replace cannot do this, because one mark has to become an opening or a closing one depending on its neighbors.
- **Data detection**: a typed web address becomes a link; **[[Title]]** becomes a link to the document with that title, and if there is none, a new empty document of that name is made next to the text (Scrivener's "document links").
- **Additional substitutions**: a list of what you type and what it becomes, for example "(c)" and ©, "->" and →. **Edit Substitutions...** changes the list; **Standard Substitutions** brings back the list the program comes with.
- **Auto-completion**: in script mode, the list of character names and scene headings offered while you type.

### Zoom, typewriter scrolling, and fixed width

- **Ctrl+mouse wheel** zooms the area under the mouse (in a mind map the wheel alone does, too), wherever it is: the editors, the binder, the inspector, the outliner, the corkboard (cards and their text together), a mind map, focus mode, and windows of their own (Quick Reference, the writing tools); the keyboard can be somewhere else. Each area keeps its zoom until you change it again.
- **Ctrl++ / Ctrl+-** or the zoom box in the footer enlarge the text on screen without changing the font size. **View > Reset Zoom** (**Ctrl+0**) goes back to the default text zoom.
- **File > Options > Editing** sets the zoom every area starts with ("Default text zoom", for each area of the window and each part with a zoom of its own: the synopsis, the notes, the bookmark lists, the bookmarked text, the snapshot list and text, the object list and sheet in the inspector and in the Objects window, new mind maps) and whether the editors reopen with the zoom they had last ("Reload the main editors' last selected zoom").
- **Where you were.** {{APP}} remembers, with the project, the place of the cursor and the part of the text on screen for every document: shown again (from the binder, a link, Back and Forward, in the copyholder, a Quick Reference panel, or after reopening the project), a document opens where you left it. A folder in the combined text remembers which of its documents had the cursor. A search result or a link that points to a certain place goes there instead. Pictures keep their zoom and PDF files their zoom and page.
- **Typewriter scrolling** (**View > Text Editing**) keeps the line you are typing in the middle of the screen.
- **Fixed width editor** shows the text as a centered column of comfortable width (500 px at 100 % unless you change it), however wide the window is. Switch it off, or change the width, under **File > Options > Appearance > Main Editor** ("Use fixed width editor", "Text column width"), or with a right-click on the paper (**Appearance > Text Column Width**). The column's paper is #d1d495 and the area beside it #999999 as standard ("Paper" and "Beside the text column" among the colors of the Main Editor); they stay the same when you choose another theme, until you change or reset them.
- **Border beside the text.** Left and right of the text the paper has a border in its own color, so that the text does not touch the edge of the paper: 10 px at 100 % for new projects, and it grows with the zoom. It lies outside the text column, so the lines break where they did. Change it under **File > Options > Appearance > Main Editor** ("Border beside the text", 0 to 100 px) or with a right-click on the paper (**Appearance > Border Beside the Text**). Projects made before 0.40.2 keep the look they had, without a border, until you give them one. A click on the border puts the cursor at the start or the end of the line beside it.
- **Clicking and right-clicking** never move the view: the cursor goes where you click, and the text stays where it is on screen (before 0.40.2, a click or right-click near the top or bottom edge, or a right-click beside the text, could make the text jump).

### Page view

**View > Text Editing > Page View** (also in the menu of the **View** toolbar button) shows your text on sheets of paper instead of one endless column. The footer then shows the page of the cursor and the number of pages, for example "Page 3 of 12". Choose the command again to return to the column. The color of the desk around the pages is under **File > Options > Appearance > Main Editor** (or right-click > **Appearance** while the pages are shown).

The pages are a way of looking at your text, nothing more. They show the paper you chose for them, but not what a compiled or printed manuscript will look like: you write in pieces, and titles, fonts, and margins are decided when you compile (section 13). Nothing about the pages is stored in your documents.

- The size of the sheets and their margins are set under **File > Options > Appearance > Main Editor** (**Paper in Page View**) or, together with the other papers of the project, under **File > Paper Size and Margins…** (below). They show only while Page View is on. Without it, the text is one column; its width is set on the same page of the options.
- Zoom enlarges sheets, margins, and letters together. A sheet that is wider than the editor can be scrolled sideways. As in the column view, indents and tab stops keep their real length, so line breaks can differ a little between zoom levels.
- In the combined text, every document starts on a sheet of its own, and its last sheet ends just below the text, so short documents do not fill the screen with empty paper.
- Page view applies to everything that shows your texts in the main window and in quick reference windows: both editors and the copyholders. Notes keep their plain look, and focus mode has its own paper.
- The color around the sheets is **Around the pages (page view)** under **File > Options > Appearance > Main Editor**.

### Paper size and margins

A project has three papers, because they can differ: you may write a book in A5 while your printer can only do A4. Each paper is set in a place of its own, and **File > Paper Size and Margins…** (since 0.112.0) shows all three together:

| Paper | What it is for | Its own place |
| --- | --- | --- |
| **Page View** | how the pages look on the screen while you write | **File > Options > Appearance > Main Editor**, **Paper in Page View** |
| **Compile** | the finished book or file (Word, PDF, and others) | **File > Compile…**, **Paper** |
| **Printer** | the paper in your printer, for **File > Print Current Document** | **File > Print Settings…**, tab **Page** |

It is the same setting in both places: what you change in one shows in the other. A change of one paper leaves the other two as they are.

- **Same paper for all three** sets the size of all three in one step. Their margins stay. When the papers differ, it says **Different papers**.
- Every list has A4, A5, US Letter, and others; **Other Size…** takes a size of your own or landscape. **Margins…** opens the size and the four margins of that paper.
- **Compile** has no margins here: they come from the compile format, because they belong to its look. **The compile format's** in the list takes the size of the format as well. A format made for a certain book size, such as *Paperback (6 x 9 in)*, keeps its size until you choose another one while that format is chosen. E-books have no paper.
- **Show the text on pages** is the same as **View > Text Editing > Page View**.
- **Suggest these papers for new projects** puts them into the **New Project** window from now on. There, **Paper** sets all three in one step.

**Projects made before 0.112.0** show, print, and compile as they did: compiled files have the size of the compile format until you choose another one. A version before 0.112.0 (on another device, for example) knows only that size for compiled files. In those versions the paper of the pages was set in the **View** menu, under *Text Editing*, as *Page Size and Margins*.

### Scriptwriting

Screenplays, stage plays, and comic scripts are written in **script mode**. A script is made of *elements*: scene heading, action, character, parenthetical, dialogue, transition, and so on. Each element has its place on the page, and in script mode the **Tab** and **Enter** keys take you from one element to the next, so you never set an indent by hand.

**Switching it on.** Click into a document and choose **Format > Scriptwriting > Script Mode** (**Ctrl+8**). The menu entry names the script format of the project, for example *Script Mode - Screenplay*. Script mode belongs to the document: scripts and ordinary texts live side by side in one project, and scripts have a **yellow icon** in the binder. Choose the command again to switch it off; the text keeps its look. A new document created among scripts (in a folder whose texts are all scripts) is a script as well.

**The footer.** In a script, the footer of the editor shows, in place of the word count, what **Tab** and **Enter** will do at the cursor, and on the right a pop-up menu with the element of the current paragraph. Choose another element from that menu and the paragraph is reformatted. Text that is not an element of the script is shown as **General Text**.

**Tab and Enter.**

- **Enter** at the end of a paragraph starts the element that usually follows: action after a scene heading, dialogue after a character name, and so on.
- **Enter** on an empty line opens the list of elements at the cursor; press the letter that is underlined in the list (S for scene heading, C for character ...). **Format > Scriptwriting > Show the List of Elements** (**Ctrl+\\**) opens the same list at any time.
- **Tab** on an empty line changes the line to another element; press it again for the next one, **Shift+Tab** to go back.
- **Tab** at the end of a paragraph does what suits the element: after a character name or a line of dialogue it starts a parenthetical, and in a scene heading it types " - ", ready for the time of day.
- **Enter** in the middle of a paragraph splits it; both halves keep the element. **Shift+Enter** is a line break inside the paragraph.
- Elements written in capitals (scene headings, character names, transitions) turn what you type into capitals. Parentheses and prefixes such as "SFX: " are typed for you.

**Auto-completion.** While you type, a small list offers what fits the element: INT. and EXT. at the start of a scene heading, the times of day after its " - ", the places and character names already used in the document, and stock transitions such as CUT TO:. **Enter** or **Tab** takes the marked entry, the arrow keys choose another, **Esc** closes the list.

**Changing elements.** **Format > Scriptwriting > Change Element To** changes the paragraph with the cursor, or all selected paragraphs. Choosing an element there in an ordinary document makes the document a script. Every element is a command, so you can give your favorites a shortcut under **File > Options > Keyboard**.

**Script formats.** A project uses one script format for all its scripts. **Format > Scriptwriting > Script Format** lists *Screenplay*, *Stage Play*, and *Comic Script*, the formats of add-ons, and your own. When you choose another format, the scripts of the project get the new layout: every element becomes the element of the same kind in the new format (action becomes a stage direction, for example). An element without a counterpart becomes general text that keeps its look; the question before the change names these elements.

**Script Settings.** **Format > Scriptwriting > Script Settings…** changes the format of the project or builds a new one:

- the name of the format, its font (by default the typewriter font of your system: Courier Prime, Courier New, or a similar font) and size, and whether lengths are in inches or centimeters;
- the list of elements: add, remove, and reorder them (the order is the order of the list of elements and of **Tab** on an empty line);
- for each element: name, kind (what it is to other programs: scene heading, action, character ...), and its letter in the list; bold, italic, underlined, capitals, and color; alignment, indents from both margins, empty lines before it, and line spacing; what **Enter** and **Tab** do; a text that is typed before and after the paragraph; and the lists for auto-completion;
- a preview of all elements.

A renamed element keeps its paragraphs in every script of the project. The **Manage** button starts from another format, loads or saves a format file (*.qbscript*), and saves the format for use in other projects.

**Good to know.**

- The keys and the lists work the same in the combined text, in the second editor, in copyholders, in Quick Reference panels, and in focus mode. Only the editors of the main window have the footer with the hints; elsewhere **Ctrl+\\** shows the list of elements.
- Page view (above) shows a script on sheets; with the usual typewriter font at 12 points, a page of a screenplay is roughly a minute of film, but the pages on screen are not the pages of the compiled file.
- The font and the indents of the elements belong to the script format, not to the document. The files of your scripts contain only the names of the elements (section 18).
- Getting scripts in and out, in the formats of other screenwriting programs: section 14. Compiling a whole script: section 13.
- Scripts need version 0.10 or later. A project that contains scripts says so in its project file, and from this version on {{APP}} asks before it opens a project that needs a newer version than the one running. Versions 0.9 and older do not ask: they show scripts as ordinary text and lose the elements of every script you look at there.

---

## 5. Three ways to look at your project

Choose the view with the three toolbar buttons or with **Ctrl+1**, **Ctrl+2**, and **Ctrl+3**.

### Combined Text (Ctrl+1): many documents as one text

Select several documents in the binder (Ctrl+click or Shift+click) or a folder, and press **Ctrl+1**. All the texts appear one after another, separated by a thin dashed line, and you can write in all of them as if they were one document. Changes go into the right documents automatically. Show the document titles between them with **View > Text Editing > Show Titles in Combined Text**. **Page Up** and **Page Down** go through it as through one text: at its top, Page Up goes to the start of the first document, and at its end, Page Down to the end of the last one.

A very large Combined Text (from 100,000 words or 400 documents on) takes a few seconds to put together; meanwhile a small window says so (0.109.0).

### Corkboard (Ctrl+2): index cards

Each document is an index card showing its title and synopsis; a document without a synopsis shows the first lines of its text instead (faded, in italics). The card of a picture shows the picture, and so does the card of a document whose synopsis is a picture (section 7). Drag cards to reorder the documents. Double-click a card to edit its title or synopsis. Press **Enter** to open the selected cards as text.

In the corkboard footer:

- **Grid** or **freeform**: in freeform mode you can place cards anywhere, like on a real corkboard. **Commit Order** then reorders the documents in the binder to match the cards from left to right, top to bottom. The arrangement you choose for a folder is remembered with that folder (since 0.90.0): the next time you show it, its corkboard is arranged the same way. A folder you never chose an arrangement for keeps the one the editor shows.
- **Label threads**: arranges the cards in rows by label.
- **Card size** of the cards, with the slider, the arrow keys or the mouse wheel over it; it is kept at once (**Ctrl+mouse wheel** over the corkboard zooms the cards and their text together, like the other areas, see section 4).

A double-click on an empty place of the corkboard makes a new card (**File > Options > Behaviors > Double-Clicking**). When you edit a synopsis on a card, **Return** ends the editing and **Shift+Return** makes a new line (**File > Options > Behaviors > Return Key**, where Return can also be set to make a new card or outliner row after the selected one).

Status stamps, freeform mode, and the arrangement by label are also under **View > Corkboard Options**; label tints for cards and binder under **View > Use Label Color In**. The columns of the outliner are also listed under **View > Outliner Options**.

### Outliner (Ctrl+3): a table

Shows the documents as a table with title, synopsis, label, status, word counts, targets, dates, and your custom metadata. Click the column button in the footer to choose columns. Click a column header to sort (for viewing only; the binder order does not change). Drag rows to reorder documents.

### Filtering the corkboard and the outliner

While the corkboard or the outliner has the keyboard, **Ctrl+F** (**Edit > Find > Find**) opens a **filter bar** at the top of the editor. As you type, only the cards or rows that match stay; the bar says how many ("2 of 9"). In the outliner, the groups of matching documents stay so that you see where they belong.

- Click the **triangle** left of the field for the options: where to look (**Titles**, **Synopses**, **Keywords**, **Text**), a **label**, a **status**, a **keyword**, whether the document is **included in compile**, and **Show what does not match**. Several choices together narrow the list further.
- The filter stays while you open other folders, so you can walk through the project looking only at, say, one character's scenes.
- **Done** removes the filter and shows everything again.

Dragging cards still reorders the documents: a card dropped between two cards you see lands beside them in the binder. **Commit Order** of the freeform corkboard is switched off while a filter hides cards.

---

## 6. Two editors, bookmarks, and quick reference

### Split editor

Click the split button at the right of the editor header to show a second editor. Alt+click splits in the other direction. **View > Split Editor** offers the same choices. **F6** jumps between the editors. Clicking in the binder shows the document in the editor you used last; **Navigate > Binder Selection Affects** changes that to the left or top editor, the right or bottom editor, or the other editor, whichever one you are writing in.

In a corkboard or outliner, the footer button **Selection affects the other editor** (also in **View > Corkboard Options** and **Outliner Options**) makes the other editor show the card you click. This is a quick way to browse scenes while keeping the chapter overview.

**Navigate > Editor > Lock in Place** keeps an editor on its document, even when you click elsewhere in the binder.

### Copyholders

Each editor has a **copyholder**: a second, plain view inside the editor that holds one other document for reference, such as notes or a character sheet. With two editors and their copyholders, you can see four documents at once.

- **To open it**, hold **Alt** and drag a document from the binder, a corkboard, or an outliner onto the header bar of the editor. Without Alt, the drop loads the document into the editor itself. **Navigate > Open > In Copyholder** and the right-click menu of a document do the same for the selected document.
- The copyholder has a narrow header bar with the title and no footer. It shows the text of one document (or a picture or PDF); it has no corkboard, outliner, or combined text. You can write and format in it as in any editor.
- **To move it**, right-click its header bar and choose left, right, top, or bottom. The first time, it opens beside a wide editor and below a narrow one; after that, where you last put it. Drag the line between editor and copyholder to change their sizes.
- **To show another document**, drop it on the copyholder's header bar, or Alt+drag it onto the editor's header bar again.
- **To close it**, click the **X** at the right of its header bar, or choose **Navigate > Editor > Close Copyholder**. The button to the left of the X closes it and opens the document as a quick reference window instead.

**Navigating with a copyholder.** While an editor shows a corkboard or an outliner and has its copyholder open, the **Selection affects** button in the footer has three positions. The first click makes your selection open in the other editor, as usual. The second click turns the arrow so that it points into the box: now the card or row you click opens in the copyholder. A third click switches it off. A useful arrangement: the manuscript in the left editor, an outliner of your research in the right editor with its copyholder below, and **Navigate > Binder Selection Affects > Left or Top Editor**. The binder then drives the manuscript, and the outliner drives the copyholder.

The copyholder, its place, and its document are remembered with the project.

### The editor header

The header above each editor shows the document title and holds the **back** and **forward** buttons (**Ctrl+[** and **Ctrl+]**), a menu of the document's sections, and buttons for the previous and next document (**Alt+Shift+Up / Down**); between back and forward sit the two buttons of the sticky notes (a new note and their list; section 4, Sticky notes).

- **History**: each editor remembers the documents it has shown. Hold the back or forward button down (or right-click it) for a list and pick a document to go straight to it; **Navigate > Back To** and **Forward To** show the same lists. The history is kept with the project.
- **The icon** beside the title stands for the document. Click it for a menu (Lock in Place, Reveal in Binder ...). Drag it like a document in the binder: onto the other editor's header bar, into the binder, onto a collection tab, onto the Quick Reference or Bookmarks button of the toolbar, or onto text to make a link.
- **Documents > Group** (**Ctrl+Shift+J**, also in the binder's context menu) moves the selected items into a new folder at the place of the first one; its title is ready for typing. With the keyboard in the binder, **Edit > Undo** takes the whole step back.
- **Documents > Convert > Convert Sheet to Object** (also in the binder's context menu) makes an Object (section on Objects) of each selected sheet document, for example a character or place sheet: the title is the name, the text goes into **Other**, a picture in the text becomes the picture. The name of the folder (Characters, Places) chooses the kind; for another folder you are asked. The binder item stays: selecting it shows the Object in the inspector, and Return opens it in the Objects window. The document keeps its text (a Scrivener project sees a normal document); the link is kept in the project's own Objects data. **Edit > Undo** with the keyboard in the binder takes it back.
- **Navigate > Go To** lists the whole binder as a menu and loads the chosen document into the active editor. **Navigate > Enclosing Group** shows the folder or group the document belongs to, with the document selected there.
- A **double click on the divider** between two editors makes them the same size.

### Dragging and dropping at a glance

| Drag ... | onto ... | and ... |
|---|---|---|
| a document (binder, collection, corkboard, outliner, header icon, bookmark) | an editor's header bar | it is shown in that editor; with **Alt**: in its copyholder |
| | text in an editor | a link to the document; on selected text, that text becomes the link |
| | text, with **Alt** held down | the text of the document is inserted |
| a picture from the binder | text in an editor | the picture is inserted |
| a document | the **Quick Reference** button of the toolbar | each document opens in a panel of its own |
| | the **Bookmarks** button of the toolbar | it is added to the project bookmarks |
| | a collection tab, a bookmark list | it is added |
| | the header bar of a Quick Reference panel | it is shown in that panel |
| | the file manager or the desktop | it is saved there as a file (see "Exporting documents") |
| selected text | the binder | a new document with that text; the text stays where it was |
| files from the file manager | the binder or a corkboard | they are imported |
| a web link from a browser | a folder in the binder, the corkboard, the outliner | the page is imported (add-on Web Page Import, section 14) |
| a picture file, or a picture from the binder | the index card in the inspector (picture mode) | it becomes the picture of the card |
| keywords from **Project > Project Keywords** | a document in the binder, a collection, the corkboard, the outliner; the keyword list of the inspector | they are assigned; with **Alt**: together with the group they belong to |

Some desktops use Alt+drag to move windows. If Alt+drag does not arrive in the program, change the modifier key for moving windows in the settings of your desktop (KDE: System Settings, window behavior; the exact place differs between versions), or use the menu commands instead (**Navigate > Open > In Copyholder**, **Project > Project Keywords > Assign to Selected Documents**).

### Quick Reference panels

A Quick Reference panel is a document in a window of its own, for example to keep a character sheet in view while you write. Text in a panel can be edited and formatted like in the editor (the shortcuts of the Format and Insert menus work there).

**To open panels:**

- **Navigate > Open > As Quick Reference**, or the Quick Reference button of the toolbar, for the selected documents.
- Press **Space** on the corkboard or in the outliner, or in the binder and in a collection or search result list when **View > Quick-Add Keys in the Binder** is on (see section 2, the binder's keys). Without that option, Space in the binder belongs to typing a name to jump to it.
- Drag documents onto the **Quick Reference button** of the toolbar: each one opens in a panel of its own, and the editor keeps its document.
- **Navigate > Open Quick Reference** shows the whole binder as a menu, so you can open a document without selecting it first.

**In a panel:**

- The **title** in the header bar can be edited (it renames the document). The **icon** beside it opens a menu (Reveal in Binder, Open in the Editor, add to or remove from the project bookmarks) and can be dragged like the document itself. Drop a document on the header bar to show it in this panel.
- The button at the **top right** shows the **synopsis**, the **notes**, the **keywords**, or the **metadata** of the document below its text. What you change there changes the document.
- The **footer bar** shows the word count; the **Labels** and **Status** toolbars set label and status.
- The **bookmark button** at the left of the footer bar opens the **project bookmarks** beside the document. A click on a bookmarked document shows it in the panel, so one panel is enough to move between your notes. Drag bookmarks into another order, drop documents in, and remove a bookmark with the ➖ button (the document stays in the binder). Files and web links open with a double click.
- The ➕ button below the bookmarks creates a **new document** and bookmarks it. The first time, you are asked for the folder (for example a "Notes" folder in Research); tick **Don't ask again** to use that folder from then on. Change it under **Project > Project Settings > Special Folders**.
- The **Float** button keeps the panel above the main window; **Window > Float Quick Reference Panels** does that for all of them.

The Window menu lists the open panels and closes them all at once. The panels that are open when you close a project come back when you open it again, with their place, size, lower pane, and sidebar (switch this off under **File > Options > Behaviors**).

### Audio and video

Audio and video files in the binder (for example interviews in the Research folder) play inside {{APP}} when the add-on **Media Playback** is installed (section 17; it comes with update 0.12). Without it, such a file shows **Open with Default Application**, as before.

**Playing.** Click the file in the binder. A video shows its picture; an audio file shows its title, artist, and length. The **footer bar** of the editor has the play controls:

- the **pause and rewind** button at the left (see below),
- **go to the start**, **skip back**, **play / pause**, **skip forward**,
- the **position**: drag the slider, or click beside its handle,
- the time, the **speed** (0.5× to 2×; slower speech is easier to type; the voice gets lower or higher with the speed, like a tape), and the **volume** (click: mute; the arrow: a slider).

A click on the picture of a video plays or pauses it; a right-click offers **Open with Default Application** as well. With the keyboard in the player: **Space** plays or pauses, the **left** and **right arrow keys** skip, **Home** goes to the start.

**Transcribing.** Split the editor, show the audio file in one editor and your transcript in the other, and keep typing: the commands of **Navigate > Media** work wherever the keyboard is, also in Quick Reference panels and focus mode.

| Command | Shortcut |
|---------|----------|
| Play / Pause | Ctrl+Return |
| Skip Back / Skip Forward (5 seconds) | Ctrl+Alt+, / Ctrl+Alt+. |
| Insert Media Timestamp (also **Insert > Insert Media Timestamp**: the same command, shown in both menus) | Ctrl+Shift+Return |
| Stop, Go to the Start, Pause and Rewind, Faster, Slower, Normal Speed, Volume Up, Volume Down, Mute, Go to Timestamp at Cursor | no shortcut (give them one under **File > Options > Keyboard**) |

The commands act on the file you opened or used last (in either editor, a copyholder, or a Quick Reference panel).

**Pause and rewind.** Switched on (the button looks pressed), every pause goes back a little, by 2 seconds unless you set another value under **File > Options > Behaviors > Playback**. When you press Ctrl+Return to type what you heard, you hear the last words again when you go on.

**Timestamps.** **Insert Media Timestamp** types the time of the player at the cursor, such as `[03:07]` (with hours from one hour on: `[1:02:03]`). **Go to Timestamp at Cursor** does the opposite: it takes the timestamp in the line of the cursor (the nearest one before or around it) and moves the player there. Timestamps are ordinary text; they can be written by hand as well (`3:07`, `[03:07]`, `1:02:03.5`).

**In a copyholder or a Quick Reference panel** the player has its play controls at its bottom. An audio file in the copyholder of the transcript's editor is a good arrangement for one editor only.

**Where it was.** When you open an audio or video file again, it continues where you paused it (switch this off under **File > Options > Behaviors > Playback**). Showing another document in the editor stops the file.

**What plays.** The add-on *Media Playback* (2.0) plays formats that are free to use: MP3, Ogg Vorbis, Opus, FLAC, ALAC, WAV, AIFF and WavPack audio; WebM, MKV and Ogg video with VP8, VP9 or Theora pictures (also MJPEG and other free formats). The add-on brings everything it needs.

**More formats.** H.264, H.265 (HEVC), AAC (M4A), AC-3, E-AC-3, DTS, MPEG-1/2/4 video, VC-1 and WMV, WMA and AMR are licensed under patents in some countries. They come with the part **Extra Video and Audio Formats**, which is in the program like the others; **Help > Add-ons and Updates > Add-on Manager** switches it off when you do not want it. Whether a patent license is needed to use these formats depends on the country. While it is switched on, *Media Playback* uses it, and MP4/M4V/MOV, AVI, MPEG, WMV, FLV and 3GP files play as well (not WMA Pro and WMV 9). Without it, such a file shows a message under the player that names its formats and this part; everything else works as before. AV1 video does not play with the built-in decoding.

The player always decodes with its own FFmpeg. (The menu **Decoding**, which offered one choice only since 0.80.0, is gone since 0.114.0.)

### Bookmarks

**Document bookmarks** (inspector, bookmark tab) link a document to other documents, files on your disk, or web pages. **Project bookmarks** are available from every document, from the bookmark button in the toolbar, and from the sidebar of Quick Reference panels. The bookmark tab of the inspector shows both lists, one above the other: **Document Bookmarks** and **Project Bookmarks**, each with its own ➕ and ➖ buttons. A click on a bookmark shows the document below the lists; a document that the editor shows already appears there as a read-only copy (write in the editor), so that the editor keeps its line width. A double-click opens the bookmark. Drag documents, files, or web links into the bookmark list, or use the ➕ button; a link dragged from a web browser keeps the title of the page. Drag a bookmark up or down to change the order. The dividers between the two lists and the text below them can be moved; the sizes you give them are kept with the project and come back after a restart or a program update, also when no bookmark is chosen at that moment. Documents dropped on the **Bookmarks button** of the toolbar become project bookmarks; so do the selected documents with **Documents > Add to Project Bookmarks**; the inspector then shows its bookmark tab with the new entry selected.

---

## 7. The inspector

The buttons at the top of the inspector switch between:

- **Synopsis and notes**: the synopsis is a short summary that appears on the index card. You can use a picture instead of text: click the picture button of the card and drop an image file or a picture from the binder on the gray area (or double-click the area to choose a file; right-click to remove the picture). Below it are the **document notes** (or, switched with the small menu, the **project notes**, shared by the whole project). **Navigate > Inspect > Go to Synopsis** (**Ctrl+Alt+Y**) and **Go to Document Notes** (**Ctrl+Alt+N**) put the keyboard there from the text; **Alt+2** goes back to the editor. Since 0.93.0 the notes (document and project notes) start as plain text: no font, size, first-line indent, paragraph spacing or style from the project's text formatting, in the font of the program's interface at the notes' zoom. Formatting appears only when you apply it yourself (the format bar, the menus, shortcuts) and then stays. Notes that already have text keep the look they had. Text pasted into the notes is plain; **Edit > Paste With Formatting** (**Ctrl+Alt+Shift+V**) keeps the formatting it brings.
- **Bookmarks**: the bookmarks of the document and those of the project. A click on a bookmark of a document of the project shows its text below the lists. You can write and format there as in an editor (the format bar, the Format menu and their shortcuts act on it while the cursor is in it): everything goes into the document and its file at once, and an editor that shows the same document shows the change at once. The text there has a zoom of its own.
- **Mind Map**: a board of notes for the document or folder (see "Mind maps" below).
- **Objects**: the characters, locations, environments, points of interest, weather, and other things of your story, each with a sheet of its own and links between them (see "Objects" below).
- **Metadata**: label, status, section type, include in compile, created and modified dates, **custom metadata**, and **keywords**.
- **Snapshots** (section 11).
- **Comments and footnotes**.

Writing tools of add-ons may add tabs of their own; their buttons come first in the row, for example **Transcriptions** of Speech Transcription (section 10).

**The inspector's own zoom.** **Ctrl+mouse wheel** over a part of the inspector makes that part larger or smaller, without changing the editors. The tabs with two parts have a zoom for each: **Synopsis and notes** (the card, the notes), **Bookmarks** (the list of the document's bookmarks, the list of the project's bookmarks, the bookmarked text below them: three zooms), **Snapshots** (the list, the text of the snapshot), **Objects** (the category buttons with the list, the sheet). (Until 0.103.1 a **Zoom** list at the bottom showed the zoom of the part; since 0.104.0 the inspector zooms as every other part of the window does, with Ctrl+mouse wheel.) The other tabs (Metadata, Comments, the tabs of add-ons such as the Translation Helper) and the rows of buttons at the top and the bottom share one zoom, and everything in them takes it: texts, fields, buttons and lists; with **View > Zoom Inspector Tabs Separately** Metadata and Comments keep one each, and the add-ons' tabs one together.

**The inspector remembers** with the project which tab was open, where you put the dividers inside the tabs, the bookmark shown, and the object shown on the Objects tab.

**Comments of a folder.** With a folder in the editor (as a corkboard or an outliner), the comments and footnotes tab lists the comments and footnotes of every document inside the folder and its subfolders, grouped by document. A click on the name of a document opens it; a click on **Comment ▸** (or **Footnote ▸**) opens the document and shows that place; the text of a comment or footnote can be changed right there. In the combined text (several documents as one text), the tab lists the notes of all documents shown.

### Mind maps

Every document and folder can have a **mind map**: a board on which you put notes anywhere, connect them with lines and arrows, color them, and group them on background shapes. Boards can be saved as Scapple files, and Scapple files can be read (see *Files and Scapple* below). Click the **Mind Map** button of the inspector (between Bookmarks and Metadata). The button is underlined when the document has a mind map.

**A fixed mind map (0.92.0).** Normally the tab shows the mind map of the document or folder you have selected. You can fix it on one item instead: the tab then keeps showing that item's mind map, whatever you select in the binder or open in the editor. This is for a board you want beside you while you write, such as a plot map kept on a folder. Three places do the same thing:

- **In the binder**, move the mouse over a row: a small pin appears near its right end. Click it, and that item is fixed; its pin stays and is filled. A click on the filled pin releases it. Clicking a pin selects nothing.
- **In the Mind Map tab**, the pin button at the right of the small bar fixes the board the tab shows and releases it again. While a board is fixed, the bar names its item (*Fixed: Plot*, right after the overview button; a long title is shortened, and the whole title shows when you rest the mouse on it), so that it is clear the board does not belong to the selected document.
- **In the menus**, **Navigate > Inspect > Fix the Mind Map of This Item** and **Navigate > Inspect > Release the Fixed Mind Map** (they have no shortcuts at first; give them some in the options if you like).

While an item is fixed, a slim bar at the bottom of the binder says *Mind map fixed:* with its title and has the button **Release**. At most one item of a project is fixed; fixing another one moves the fixing. An item without a mind map can be fixed too: the tab shows an empty board to start on. Only the Mind Map tab is fixed; the other tabs of the inspector follow the selected document as ever, and a board opened in a large window stays what it is. The fixing is kept with the project on this computer when you close it, and it is released when the item goes into the Trash.

**In the inspector** the board fills the tab. The small bar above it has **New Note**, **New Background Shape**, **Zoom to Fit**, **Menu** (all commands: File, Edit, View, Notes, Format), the **overview** button (see *Looking around*), and **Open in Window**. The bar below it counts the notes and has the zoom slider. **Open in Window** shows the same board in a large window with the same menus in its menu bar and an inspector on the right (**Note Format**, **Note Styles**, **Document Settings**); changes in one place show at once in the other. A right-click on the board opens the commands for what is under the mouse. A new note (button, menu or a double-click) takes the keyboard at once, also when it was in the binder before: what you type replaces its selected text (0.94.0).

The commands of a mind map are in these menus of its own, not in the menus of the main window. Below, **Menu > Notes > Connect** means: the **Menu** button of the inspector's board, then **Notes**, then **Connect** (in the large window: **Notes > Connect** of its menu bar). While the board has the keyboard, its keys come first: **Ctrl+Z** undoes a change of the board, **Ctrl+F** finds in its notes, **Ctrl+P** prints it.

**The format bar works on notes** (0.99.0). While the board has the keyboard, the format bar acts on its notes: with one or several notes selected, on the whole text of each (**Bold**, **Italic**, **Underline**, **Strikethrough**, **Text Color**, **Automatic Text Color**, the four alignments, **Bigger**, **Smaller**, **Clear Formatting**); with a note being edited, bold, italic, underline and strikethrough act on the selected words only. The buttons show the state of the selection (when it is mixed, they show the neutral state). What a note cannot hold is greyed, not hidden: the style list, the font and size fields (use **Bigger** and **Smaller**, or the size field of the board's Note Format part), the line spacing, highlight, superscript, subscript, lists, indents, tables and pictures. Each change is one undo step named after it.

**Several notes at once** (0.99.0). Every command of a note's right-click menu (colors, shape, border, style, icons and the rest) changes all selected notes in one undo step, also when you right-click one of them. A note with a fill color and no text color of its own shows black or white text, whichever reads better on the fill, whatever the board's color.

**Help for mind maps.** **Help > Mind Map Help** (also the **?** button at the right end of the board's bar, and **Menu > Help** of the board) shows a short guide with pictures: how to make notes, how to draw a line (drag a note onto another), how to draw an arrow (hold **Alt** while you let go; **Ctrl+Alt** for an arrow back, **Ctrl+Alt+Shift** for both ends), words on a line, and background shapes. Its button **Open Example Board** (also **Menu > Help > Open Example Board**) opens a practice board in a window of its own, with notes to drag onto each other and finished examples of lines and arrows. Nothing on the example board belongs to your project, and it is not saved.

**Notes.**

- **Double-click** an empty place: a new note, ready for typing. **Ctrl+Enter** makes a new note below the selected one (stacked). With **Ctrl** at the double-click, the new note is connected to the selected notes; with **Alt**, by an arrow towards it; with **Ctrl+Alt**, by an arrow back.
- **Double-click** a note to change its text; **Esc** or a click outside ends the editing. A short note becomes as narrow as its text; a long one wraps at the width of new notes (both in **Menu > File > Mind Map Options…**).
- **Drag** notes to move them; with **Ctrl** at the drop they are copied. **Arrow keys** move the selected notes when **Menu > Edit > Arrow Keys Move Notes** (**M**) is on (with **Shift** by 10 px); otherwise they select the next note in that direction. **Enter** or **F2** edits the selected note, **Delete** removes the selected notes.
- **Drag a note onto another** to connect the two with a line; again to remove the line. With **Alt** the line gets an arrow towards the note dropped on; with **Ctrl+Alt** an arrow back; with **Ctrl+Alt+Shift** arrows at both ends.
- **Double-click a line** to put a new note into it, or a line's label to change it (**Menu > Notes > Connection Label…**).
- **Menu > Notes > Connect** (**Ctrl+.**), **Connect With Arrow** (**Ctrl+Alt+.**), **Remove Arrows** (**Ctrl+,**), and **Disconnect** work on the selected notes: the first one you selected is the center.
- **Menu > Notes > New Connected Note** makes a note left of, right of, above, or below the selected one, connected to it (with or without an arrow).
- **Menu > Notes > Split** (**Ctrl+Shift+K**) divides a note at the cursor; **Merge** joins the selected notes.
- **Menu > Notes > Stack** (**Ctrl+'**), **Align**, **Distribute**, **Make Same Width / Height**, **Auto-Fit**, **Bring to Front**, **Send to Back**.
- **Menu > Edit > Add Link…** (**Ctrl+K**) links text of a note to a web page or a file; documents dragged from the binder onto the board become notes with links to them. A click on a link opens it: a document opens as document links in the text do (**File > Options > Behaviors**).
- **Menu > Notes > Add Notes to the Binder** turns the selected notes into documents inside the document or folder the board belongs to, in the reading order of the board.

**Notes linked to documents (0.108.0).** A note made by dragging a document or folder from the binder onto the board stands for it: it shows the document's title (linked, a click opens it), its **label color** as a band at the note's left edge, and its **icon** at the top left corner (at the next free corner when the note has an icon of its own there; on an input of the story logic, whose tick box is at the left, at the top right). When you rename the document, give it another label or another icon, the note follows; text you wrote below the title stays. Notes made this way on boards of older versions are linked too.

**Auto-map (0.108.0).** **Menu > Notes > Auto-Map of the Binder** lays out the board's own folder (or document) and everything below it in the binder as linked notes, as a tree from left to right, each note joined to its parent's by a line; what was on the board already stays where it is, and the tree starts below it. From then on the board follows the binder: a new document appears next to its parent's note, a document moved in the binder takes its note (and the notes below it) to its new parent, a renamed one gets its new name, and a document moved to the Trash or deleted loses its note. Notes and lines you add yourself stay, and you can move the auto-map's notes as you like (only a document that moves to another parent moves its note again). The command is available for a board whose folder or document has something below it. Switch it off again with the same command: the notes stay, as your own. A board locked with **Prevent Editing** waits until it is unlocked. For the whole manuscript, use the board of the **Draft** folder.

Since 0.109.0 a note of the auto-map whose document leaves the board's folder goes only if you did not change it. A note with your own text after the title, an arrow, an icon, a line to a note of your own, story logic or a tick stays on the board as an ordinary note. A board keeps the parts of its file that this version does not know (written by a newer version or by another program) and writes them back unchanged. A project whose boards use linked notes, the auto-map or story logic names 0.108.0 as the version it needs, so that an older version warns before it opens the project instead of losing them when it saves.

**Story logic (0.108.0).** With story logic you decide when an event of your story is reached. Make a note for the event, and let the notes it depends on point at it with arrows (drag a note onto the event with **Alt**, or **Menu > Notes > Connect With Arrow**). Then choose the event's function in **Menu > Notes > Story Logic** (also in the note's right-click menu):

| Function | The event is reached when |
|----------|---------------------------|
| **AND: All Inputs** | every note pointing at it is reached |
| **OR: At Least One Input** | at least one of them is reached |
| **XOR: Exactly One Input** | exactly one of them is reached |
| **NOT: None of the Inputs** | none of them is reached |

For example, *file1* and *file2* point at the event *He can now break out of the prison* with **AND**. The notes that point at an event and have no function of their own are its **inputs**: they get a tick box in the middle of their left edge. Click the box to tick an input when it has happened in your story (again to untick it), or use **Menu > Notes > Story Logic > Ticked** (**Ctrl+Alt+T**) for the selected inputs. The event shows its function in a small badge on its top edge; once it is reached, the badge turns green and a green frame goes around the note. A reached event can itself point at the next event and so count as one of its inputs, so that whole chains of conditions can be built. An event without inputs is never reached; events that wait for each other in a circle are not reached either. A line with arrows at both ends makes no input. Ticks and functions are kept in the board, and every tick can be undone. The ticks are set on the board only; the binder's status of a document is not used for them. Notes of the auto-map can be inputs and events like any other note.

**Background shapes** (**Menu > Notes > New Background Shape**, **Ctrl+Shift+G**) are colored areas behind notes. Made with notes selected, the shape surrounds them. A **magnetic** shape (**Menu > Notes > Magnetic**, **Ctrl+Shift+M**) takes the notes on it along when it is moved. A new shape starts medium gray (#808080) and not magnetic; **File > Options > Extras > Mind Map** (and **Menu > File > Mind Map Options…**) sets the fill, the border and **Magnetic** that new shapes start with. (Before 0.93.0 a new shape was pale gray and magnetic; a color you had chosen there stays, and a stored **Magnetic** was switched off once.)

**The right-click menu of a note** (or of a background shape) changes the selected notes: **Fill Color**, **Text Color**, and **Border Color** offer the colors of your project's labels, the six colors of the format bar (red, blue, yellow, green, white, black), and **Other...** for any color, the same choice everywhere in {{APP}}; **Shape** is **Rectangle**, **Rounded Rectangle**, **Cloud**, or **Jagged** (a note without a border gets a thin one, so that the shape shows); **Border** sets the thickness; **Icons** puts up to eight icons on a note, one at each corner and one in the middle of each side, chosen from the icons of the binder (**Documents > Change Icon**), your own icons included. Right-click near a place of an icon to remove just that one; **Remove All Icons** clears them.

**The right-click menu of a line** belongs to that line only, so that other lines of the same notes are not changed: its arrows (**No Arrows**, an arrow to either note, or **Arrows at Both Ends**), **Line Color**, **Icon in the Middle** (an icon drawn in the middle of the line), the label, **Insert a Note on the Line**, and **Disconnect**. Each change can be undone on its own.

The icons, line colors, and line icons are {{APP}}'s own additions; they are kept in the board file in elements Scapple does not read (a board exported as a Scapple file has the notes, lines, and arrows without them). **File > Options > Extras > Mind Map** sets the size of the icons and the shape of new notes.

**Look.** **Menu > Format** has bold, italic, underline, strikethrough, bigger and smaller (**Ctrl+Shift+>** and **Ctrl+Shift+<**), text, fill, and border colors, border thickness (none, 1 to 5 px) and style (rounded, square, jagged, cloud), shadow, and **Fade** (**Ctrl+Shift+F**, the note is shown pale). **Note Styles** store a look under a name; **Menu > Format > Note Style** lists the note styles (a click applies one; 0.99.0), then **New Note Style From Selection**, **Redefine Note Style From Selection…** and **Delete Note Style…** (these two ask which style); it applies one (**Ctrl+Alt+1** to **9**, **Ctrl+Alt+0** for Default), makes one from the selected note, or copies and pastes the look of a note (**Alt+Shift+C** / **Alt+Shift+V**). **Document Settings** in the window's inspector set the background, the text color, the font, and the direction of the writing of the board (and **Set As Defaults** for new boards).

**Background.** A right-click on an empty place of the board (in the inspector or in the window), **Menu > Format > Background Color**, or the background button of **Document Settings** offers the colors of your project's labels, the six colors of the format bar, the default (**Default for Light Themes** or **Default for Dark Themes** in the menus, **Use Default** in Document Settings), and **Other...**. A board has a background of its own for light themes and one for dark themes: the color you choose is kept for the kind of theme in use, and the other kind keeps its own. A board without a color of its own shows the default of **File > Options > Extras > Mind Map** ("Background of boards", one for light and one for dark themes) and follows it when you change it. **Set As Defaults** in Document Settings makes the board's background the default of the kind of theme in use. A board keeps its background color also when there is nothing on it yet.

**Zoom and place.** Every board remembers, with the project, its zoom and the part of it on screen, one for the inspector and one for the large window. A board you have never zoomed opens at the default zoom of mind maps (**File > Options > Editing**, "Default text zoom").

**Selecting.** Click, **Shift+click** or **Ctrl+click** to add, drag a frame around notes, **Ctrl+A**. **Menu > Edit > Select** has notes stacked below, notes on the selected shapes (**Alt+A**), connected notes (**Ctrl+Shift+A**), and whole connected clusters; below it are **Invert Selection** (**Alt+Shift+I**) and **Deselect** (**Ctrl+D**).

**Looking around.** Zoom with the **mouse wheel** or a two-finger swipe on a touchpad (around the pointer, with or without **Ctrl**; since 0.100.0), **Ctrl++** and **Ctrl+-**, **Actual Size** (**Ctrl+0**), **Zoom to Fit** (**Ctrl+9**), **Zoom to Selection** (**Ctrl+Shift+8**), and **Zoom to Random** (**Ctrl+Shift+R**). Move the board by holding the **right mouse button** and dragging (a right click that does not move opens the menu when you let go; since 0.100.0), by holding the middle button and dragging, or by holding **Space** and dragging; hold **Z** to see the whole board for a moment. A sideways swipe on a touchpad, or **Shift** with the mouse wheel, moves the board sideways. **Menu > Edit > Find** (**Ctrl+F**) finds and replaces text in the notes. **Menu > View > Page Guides** shows where the pages end when printing.

**The overview (0.93.0).** A small map in the top left corner of the board shows all of the board in small, and a frame for the part you see now; the frame moves and changes its size as you scroll and zoom. Notes, background shapes and lines are drawn in their colors; the text of a note is shown only where it can still be read at that size, otherwise the note is its colored frame. Click in the overview to move the view to that point; drag the frame to move the view with it. The zoom stays, and a board that is locked (**Prevent Editing**) can be moved around too. The mouse wheel over the overview works as over the board (**Ctrl+wheel** zooms). Drag the grip in its lower right corner to change its width; a click on the grip that does not drag moves the view as a click elsewhere does (it starts at a fifth of the view's width, at least 80 px, and is never wider than half of the view); the height follows the shape of what it shows, never more than half of the view, and the width shrinks with it when the height would pass that. The overview belongs to the view only: it is not in exports, prints or the picture of the board. It is **automatic** at first: it shows when some of the board lies outside the view, and hides when all of it fits (with a small margin, so that it does not flicker at the edge). The **overview** button in the bar of the inspector's board (right after **Menu**) switches between **automatic** and **always shown** (the button is pressed); the same switch is the entry **Overview Always Shown** in the board's View menu (in the inspector: the **Menu** button, then **View**; in the large window: its menu bar). The choice and the sizes are kept on this computer, in the program's settings (one choice for all boards; the size of the inspector's overview and of the large window's apart); nothing goes into the project.

**Text, pictures, and files.** Paste or drop text to make a note (text with empty lines can become several notes), drop a picture for a picture note, and drop a text file to make notes of its paragraphs.

**Files and Scapple.** **Menu > File > Export** writes the board as PDF (**Ctrl+Shift+E**), PNG picture, plain text, text list, RTF, OPML outline, its pictures, or a Scapple file (*.scap*); **Menu > File > Import Mind Map or Scapple File…** reads a *.scap* file into the board. **Print** and **Print Preview** print it. **Menu > File > Prevent Editing** locks the board.

**Mind Map Options** (**Menu > File > Mind Map Options…**, and the same in **File > Options > Extras > Mind Map** of the main window): whether **Enter** ends the editing of a note (then **Shift+Enter** makes a new line), whether **Enter** on a selected note makes a new one, whether new notes take the look of the selected note, dashed lines without arrows, narrow notes for short texts, how pale faded notes are, and the size, width, color, and border of new notes and shapes.

**Where the board is kept.** A board is saved by itself, as a file in the layout of Scapple files (*content/<ID>/mindmap.scap* in the project folder; *Files/Data/<UUID>/quillbinder-mindmap.scap* in a Scrivener project, beside the document's own files). A document gets the file only when something is put on its board. Undo (**Ctrl+Z**) works for each board on its own.

{{APP}} reads Scapple files as Scapple 1.x writes them, as far as their layout is known; it was not possible to test them with Scapple itself (see the notes of version 0.17.0 in the status file).

### Objects: characters, locations, and more

**Objects** are the people, places, and things of your story, each with a sheet of fields: a character with race, height, eye color, traits, and background story; a place with its kind, its environment, and its weather; and so on. They belong to the whole project, not to one document, and are kept apart from the binder. Links connect them, so you can click your way through a background: the character sheet, the village where she lives, the landscape around it, its weather.

Click the **Objects** button of the inspector (right of the **Mind Map** button), or choose **Navigate > Inspect > Objects**. **Window > Objects** (or the window button in the tab's bar) shows the same objects in a large window of their own, with the list on the left and the sheet on the right. Changes in one place show at once in the other.

**Categories.** The colored buttons at the top are the categories: **Characters**, **Locations**, **Environments**, **Points of Interest**, and **Weather** to start with. Click one to see its objects. You can rename them, give them other colors, change their order, remove them, and add categories of your own (factions, spells, ships ...): see *Templates and colors* below.

**Making objects.** **+** in the tab's bar makes a new object in the chosen category (in the folder of the selected object); type its name at the top of the sheet. The button with the folder makes a **folder** for sorting, for example "Villages" inside Locations; folders can hold folders. Drag objects and folders in the list to move them. **F2** or a right-click renames, and the right-click menu also has **Duplicate** and **Delete…** (also in the **≡** menu of the bar). The **Filter** field shows only the objects whose name or text contains what you type.

**The sheet.** Below the colored stripe with the category and the name are the fields of the category's template. Everything you type is saved by itself, like your documents. The kinds of fields are:

- **Short text** (one line) and **Date** (in any form you like, such as "spring 1203" or "the third winter").
- **Number** with a unit (cm, years, °C ...).
- **Long text**, which can hold links (see below), and **bold**, *italic*, underlined, struck-through, colored, and highlighted words: with the cursor in the field, the format bar, the Format menu and their shortcuts (**Ctrl+B**, **Ctrl+I**, **Ctrl+U**; also in the Objects window) act on it. Versions 0.20 and 0.21 of {{APP}} show these as well.
- **Choice**: a list to choose from; you can also type something else.
- **Yes / no**.
- **Picture**: click the area (or drop a picture on it) to choose one; it is copied into the project, made smaller if it is larger than 1600 pixels. Right-click removes it.
- **Link to objects**: the linked objects are shown as colored buttons. **+** adds one: type to search, then choose an object, or choose **New in Locations: "Ashvale"** to make a new object with that name and link it at once. A click on a linked object shows its sheet; a right-click removes the link.
- **Link to documents**: documents of the binder that belong to the object, such as "Appears in" of a character or "Scenes set here" of a place. A click opens the document in the editor.

**Color button.** The **Color** button of the stripe gives an object a color of its own (or back the category's color), for example to mark the main characters.

**Links inside long texts.** In a long text field, select a word and choose **Link to Object…** (or **Link to Document…**) in its right-click menu; without a selection the name of the object is put in as a link. A click on the link follows it; **Remove Link** in the right-click menu takes it away again. In the text of a document, **Insert > Link to Object…** puts a link to an object into the text; a click on it shows the object in the inspector. When the manuscript is compiled, these links become ordinary words.

**Going back and forth.** **‹** and **›** in the tab's bar go back and forward through the objects you looked at, like a web browser.

**Linked from.** At the bottom of every sheet, **Linked from** lists the objects that link to this one (in a link field or in a text), so the village shows who lives in it. A click goes there.

**In this document.** When the document in the editor is linked to objects (through a document link field, for example "Appears in"), the tab shows **In this document:** with those objects, and the **Objects** button is underlined like other tabs with content.

**Deleting.** Deleting an object asks first. Links to it are removed from the other objects (in texts the linked word stays, as plain text). A link to it in a document says that the object no longer exists when you click it. Deleting a folder keeps its objects; they move up one level.

**Templates and colors.** **Project > Object Templates and Colors…** (also in the **≡** menu of the tab, and in the right-click menu of a category button) edits the categories and their fields:

- On the left, the categories: **Add**, **Remove**, and the arrows for the order. Removing a category that has objects asks whether they are to be deleted as well; **No** changes nothing.
- On the right, the name and the **Color** of the category, and its fields: **Add Field**, **Remove**, **Up**, **Down**. For each field, its name and its kind; a number can have a unit, a choice its list of choices (one per line), and a link field the categories it can link to (none ticked: all).
- **Use for New Projects** keeps these categories and templates for projects you make from now on. **Standard Templates** resets a category to the template it came with, or adds the standard categories you removed.
- Removing a field from a template hides what the objects have in it, but does not delete it from their files. For a standard field, **Standard Templates > Reset This Category to the Standard** brings it back with its contents; a field of your own does not come back, so rename a field rather than remove it if you may want its contents again.

**Where objects are kept.** In the project folder, in a folder *objects*: one small file per object (*objects/characters/<ID>.json* and so on), the templates, colors, and folders in *objects/schema.json*, and the pictures in *objects/images*. The project file itself is not changed, so older versions of {{APP}} open the project as before and leave the objects alone. A project in Scrivener format keeps its objects in its working copy (section 14); Scrivener does not know them. Backups include them.

---

## 8. Organizing your project

### Keywords

Keywords are tags, for example the characters or places in a scene. Add them in the inspector or manage all of them with **Project > Project Keywords** (**Ctrl+Alt+K**), where you can give them colors, assign them to the selected documents, and find all documents with a keyword. You can also **drag keywords** from that window onto documents in the binder, a collection, the corkboard, or the outliner (if the document is one of several selected ones, all of them get the keywords), or into the keyword list of the inspector or of a Quick Reference panel. Hold **Alt** while dropping to assign the group of a keyword as well. Inside the window, drag a keyword onto another one to put it into that group. Keyword colors appear on index cards.

### Custom metadata

Under **Project > Project Settings > Custom Metadata** you can add your own fields: text, checkbox, list (a fixed set of choices), or date, for example *POV*, *Location*, or *Story Day*. They appear in the inspector and as outliner columns.

### Saving the project's settings to a file

**Project > Save Project Settings to File…** writes the settings of the open project into a file of its own (*.qbsettings*): labels, status, section types, custom metadata, keywords, the default formatting, the styles, the script format, the targets, the compile settings, page view and page size, the print settings, the look (theme, colors, fonts, column width, border), the project's own options (File > Options with "This project"), and the templates and colors of the Objects sheet. The text of your documents is not part of it. Labels, section types, and the folders the compile settings name are stored by their names, so the file can be read into another project.

**Project > Load Project Settings From File…** reads such a file into the open project. When the project's settings are the same as in the file, it says so and changes nothing. When they differ, a window lists every section with what differs (for example "only in the file: Idea; only in the project: Revise") and lets you choose for each section:

- **Take from the File**: the file's settings for this section.
- **Keep the Project's**: the section stays as it is.
- **Quillbinder Default**: what a new project gets (the settings for new projects of **File > Options**, the standard labels and statuses ...).

**Take All from the File** and **Keep All of the Project's** set every section at once. Whatever you choose, nothing that your documents use is lost: a label, status, section type, keyword, custom metadata field, object category, or style that documents still use stays in the project even when the file does not have it, and the message at the end names what was kept. When the formatting or a style changes, the text of all documents follows, as when you change it yourself. Before loading, {{APP}} keeps the settings as they were in a file in the project's *settings* folder ("settings-before-loading-*date*.qbsettings"); load that file to go back.

### Section types

Section types tell Compile what each document is: *Part*, *Chapter*, *Scene*, *Section*, and so on. Set them per document in the inspector, or let {{APP}} decide by position (**Project Settings > Section Types**, "Default types by structure"), for example: folders at the first level are chapters, text documents inside them are scenes.

### Document templates

Put template documents (for example a character sheet) in a folder, then choose that folder under **Project Settings > Special Folders**. The templates appear under **Project > New From Template**. Under **Documents > Default Template for Subdocuments** you can make a folder use a template for every new document you create inside it.

### Project templates

**File > Save as Template…** saves the current project (structure, settings, and any example documents) as a template for new projects.

---

## 9. Searching

### Quick search

Type a few letters into the field in the toolbar. From two letters on, a list drops down with all the documents whose **title**, **synopsis**, or **text** contains what you typed, each kind under its own heading (since 0.109.1 all of them; before, ten of each kind). Each document is listed once, under the first kind that matches. What you type is searched as **one phrase** (since 0.109.2): "old house" finds "old house", in any case and also inside a longer word ("old housekeeper"), but not "the house was old". The list follows every change of the text in the field; while you type on, the old list and the marks in the text stay until the new list is there. **Down** and **Up** go from hit to hit and pass over the headings (since 0.106.2), and the field keeps showing what you typed the whole time (since 0.109.2). Click a hit (or choose it and press **Enter**) to open it: it is selected in the binder, the places in its text that contain what you typed are **marked**, the first one is selected and scrolled into view, and the list folds up. The field keeps what you typed (since 0.109.1): a click into it drops the findings down again, looked up anew in the project.

**Previous match and Next match** (since 0.109.2). While the findings have more than one place to go to, two arrows show at the right end of the field, after the **X**. **Next match** (the arrow down) selects the next marked place in the document you opened; after its last one it opens the next document of the list at its first place, and after the last place of the last document it starts again with the first document (the status bar says so). **Previous match** (the arrow up) goes the same way back: from the first place of a document to the last place of the document before it in the list. A document found only by its title or its synopsis is opened by one press (the status bar says where the match is) and left by the next. The arrows leave the field and the list as they are.

The **X** in the field empties the field and the list, and takes the marks and the arrows away (since 0.109.2). The marks also go when you choose another document in the binder. The quick search is the fastest way to a document whose name you know.

### Project search

**Ctrl+Shift+F**, or the magnifying glass in the toolbar, shows a search field above the binder. Type, and the binder is replaced by the purple list of results.

- Click a result to open it. **The matches are highlighted in the text**, the first one is selected and scrolled into view, and **F3** / **Shift+F3** jump from one to the next. **Ctrl+F** opens the find bar already filled with your search term.
- **Previous Hit** and **Next Hit** (the arrows up and down in the header of the results, and **Shift+F3** / **F3** while the editor's find bar is closed; 0.108.0) go through all hits of the search, one after the other: in the document shown first, then on to the next result, which opens at its first hit (going back: the result before, at its last hit). The hit you are at is marked in the full highlight color and selected; the other matches are lighter. After the last hit of the last result it goes on from the first (and the other way round), and the status bar says so. A result whose match is only in its title, synopsis, notes or keywords is opened, and the status bar says that the hit is outside the text.
- The **X** in the header of the results returns to the binder; the editor keeps the document it shows. Click the magnifying glass in the toolbar again to hide the search field.
- With the collections shown, the tab **Search Results** runs your last search again. The last search is kept with the project.

The magnifying glass at the left of the search field opens the options:

| Group | Entries |
|-------|---------|
| **Search In** | **All**, or one of: Title, Text, Synopsis, Notes, Keywords, Label, Status, Custom Metadata. A click chooses that one place. Hold **Alt** while you click (or while you open the menu) to choose several places. |
| **Operator** | **All Words** (every word must occur, in any order), **Any Word**, **Exact Phrase**, **Regular Expression** |
| **Options** | Whole Words, Case Sensitive, Invert Results (the documents that do *not* match), Search Draft Only, Search Binder Selection Only (the documents selected in the binder and everything inside them), Search "Included" Documents / Search "Excluded" Documents (by **Include in Compile**), Include Trash |

Example: to see everything that still has the status "To Do", search for `To Do` and choose **Status** under Search In.

**Save Search as Collection…** at the bottom of the menu keeps the search, with its options, as a collection that runs again each time you open it.

### Project Replace

**Edit > Find > Project Replace** replaces a text in the whole project at once.

1. Enter the text to **Replace** and the text to put in its place (**With**). Leave "With" empty to remove the text.
2. Choose **Match case**, **Whole words only**, or **Regular expression** (then "With" may use `\1` to `\9` for the groups of the expression).
3. Tick where to replace: **Titles**, **Text**, **Notes**, **Synopses**, **Custom metadata** (text fields), **Comments and footnotes** (the texts shown in the inspector).
4. Choose **Entire project** or **Selected documents only** (the documents selected in the binder, with what is inside them). The Trash is left alone unless you tick it.
5. **Count** tells you how many occurrences would change and where. **Replace All** asks once more and then does it.

Project Replace cannot be undone as a whole. Leave **Take a snapshot of every text before it is changed** ticked: every changed text then has a snapshot named "Before replacing …" to roll back to (section 11). A document whose snapshot cannot be taken (a full drive, for example) is left as it is, and the result names it. **Stop** in the progress window ends the run where it is: the result says how many documents were done, and the rest is unchanged. Titles and synopses have no snapshots; for a large change, make a backup first with **File > Back Up > Back Up Now**. A text that is open in an editor can also be taken back there with **Edit > Undo**.

Formatting stays as it is: the new text takes over the formatting of the text it replaces. A text that is not open in an editor is changed in its file, so **Edit > Undo** does not take that change back (the snapshot taken first does); the same holds for Convert Quotes, comment cards and Compare and Transfer.

### Find by Formatting

**Edit > Find > Find by Formatting** (**Ctrl+F3**) opens a small window that stays open while you work. Choose what to look for:

| Find | Finds | Extra choice |
|------|-------|--------------|
| Highlighted Text | text marked with the highlighter | limit to one color |
| Comments and Footnotes | text with a comment or footnote attached (inspector) | limit to one comment color |
| Inline Annotations, Inline Footnotes | notes typed into the text | annotation color |
| Revision Color | text typed in revision mode | which revision |
| Colored Text | text whose color you set by hand | limit to one color |
| Links | web links and links to documents | |
| Character Format | bold, italic, underlined, struck-out text (set by hand, not by a style) | which of them |
| Style | text with a paragraph or character style | which style |
| Images | pictures in the text | |

**Containing text** narrows the search to places that contain a word (for comments and footnotes, the note's own text counts too). **Next** and **Previous** select the next place. With **Search in: All Documents**, the search continues in the following documents of the binder and opens them; with **The Current Editor Only** it stays where you are. **Ctrl+G** and **Ctrl+Shift+G** repeat the search without the window. **Close** (or **Esc**) closes the window.

---

## 10. Targets, statistics, and writing tools

- **Project > Project Targets** (**Ctrl+Shift+T**): set a word or character target for the Draft and for each writing session, and optionally a deadline and your writing days. {{APP}} can then calculate how much you need to write each session. The footer shows your progress beside the word count (since 0.94.0): a small bar and, for example, "83 / 1,000 today" for the session and "12,400 / 80,000 draft" for the Draft, each only while its target is set; a click on it opens this window. The two thin bars under the quick-search box (blue: Draft; orange: session) stay, and **File > Options > Appearance > General Interface** can turn them off. Words that come into the project in one step are not counted as written in the session (0.94.0): imported text (**File > Import**, **Import and Split**, dropped files, web pages), a paste of more than 200 words, and the words a project already holds when you open it the first time. **Reset Session Now** starts the count at 0 and the tooltip of the quick-search box shows it at once. The window of the targets keeps the room of its bars, so the fields do not move when you set a target.
- **Document targets**: click the target in the editor footer.
- **Cutting targets** (0.95.0): a target may be a negative number, in every target field (the Draft, the session and a document). It is a target for cutting: "-2,000" for a session means to cut 2,000 words today, "-4,000" for a document means to bring it down to 4,000 words. Its bar fills as the count falls (a session bar by the words removed, a document or Draft bar until the count is down to the number), and a negative number is shown in red. With a negative session target, today's count is net: it counts the words removed as a number below 0, in red; with a positive target it stays as before and never goes below 0. Scrivener does not take negative targets: a negative target is kept only in {{APP}}'s own copy of a project in Scrivener format; the *.scriv* gets 0 ("no target") for it.
- **Project > Project Statistics**: words and characters in the Draft, in the compiled text, and in the whole project, plus an estimate of the page count. In a large project the counting takes a moment; the busy pointer shows it.
- **Project > Writing History**: how many words you wrote on each day. Since 0.109.2 the first change of a day counts too, and a day that was begun on another computer goes on from the numbers saved there (before, they started again at zero).

The writing tools below are built-in parts of {{APP}} since 0.100.0 (section 17): **Name Generator**, **Scratch Pad**, **Text Statistics**, **Speech Transcription** and (since 0.108.0) **Story Arc Analyzer**; each can be switched off in **Help > Add-ons and Updates > Add-on Manager**, where **Repair Parts** installs a part again that is missing or damaged (from the program's own files). Without them, **Edit > Writing Tools** says so; the Add-on Manager is in the Help menu.

### Text Statistics

**Project > Text Statistics…** counts a part of your project. Choose at the top which text:

- **Selected text** (chosen when you open the window with text selected),
- **Text in the editor** (in the combined text: all documents shown),
- **Documents selected in the binder**, with the documents inside them,
- **Draft (included in compile)**, or the **Whole project** (without the Trash).

The window has four tabs:

- **Overview**: words (counted exactly like the footer bar and the targets), characters with and without spaces, paragraphs, sentences, different words, pages at 250 words, reading time at 230 words a minute, and averages (letters per word, words per sentence and per paragraph, the longest sentence; point at it to read it).
- **Readability (estimates)**, also on the first tab. For English: the *Flesch Reading Ease* (0 to 100, higher is easier; 60 to 70 is plain English) and the *Flesch-Kincaid Grade Level* (the US school grade needed to follow the text). For German: *Amstad's Flesch index* (the same scale) and the *Wiener Sachtextformel* (about the school grade, 4 easy to 15 very hard). For every language: *LIX* (words per sentence plus the share of words with more than six letters; below 30 very easy, above 60 very hard). The language is found by itself or chosen at the top. These scores are guides, not verdicts: syllables and sentences are found by rules of thumb, and the formulas were made for factual prose, not for dialogue or poetry.
- **Word Frequency**: every word with its count and share, most frequent first. **Hide common words** leaves out articles, pronouns, prepositions and the like (English and German). Set a minimum length, look for a word, or count capitals separately. Double-click a word to search the project for it.
- **Repeated Phrases**: groups of two to six words that you used more than once inside sentences, such as a description you gave twice. Phrases of common words only are left out. Double-click to search the project.
- **Documents**: a table of the documents with words, characters, sentences, words per sentence, and their share of the whole. Click a column heading to sort; double-click a document to open it.

**Export Table…** saves the table of the current tab as a CSV file for a spreadsheet.

### Story Arc Analyzer

**Project > Story Arc Analyzer…** (since 0.108.0) draws the tension of the Draft as a graph: one point for each document
of the Draft, in the binder's order, from 0 (calm) to 100 (most tense). It works on this computer with word lists of its
own, needs no AI model and no connection, and reads English and German texts: the list of languages at the top takes
**Each document's own language** or treats them all as English or as German. A document with fewer than 12 words gets no value.

- **The graph.** **By document** spaces the points evenly, **By words** by the length of each document. The folders of
  the Draft are bands above the graph. The boxes beside the legend add the curves of **Emotion**, **Action**,
  **Explanation** and **Dialogue**. A click on a point
  selects its document in the list below; **Open Document** (or a double-click) opens it in the editor. **Reference** lays
  a schematic curve under the graph to compare with (Freytag, three acts, the hero's journey, the Fichtean curve,
  Kishotenketsu, a beat sheet, episodic, escalation); it is a pattern, not a target.
- **Zoom** (since 0.109.1). The graph opens with the whole Draft across the window, also a long one. The **Zoom** slider goes
  in from there; its left end is always the whole Draft. The mouse wheel over the graph zooms in and out around the mouse,
  and with the left button held the graph is dragged left and right (a click without a move still selects a document). The
  document numbers under the graph are thinned out (every 2nd, 5th, 10th ...) so that they stay readable.
- **The list.** Each document with its tension, its **Role** (Introduction, Exposition / Worldbuilding, Character
  development, Build-up, Conflict, Turning point, Climax, Resolution, Denouement, Transition, Reflection, or Uncertain when
  the words do not decide), its strongest feature, and **Why**: the words of the lists that were found in it.
- **Method.** **A: Rules** weighs the features found (conflict, suspense, action, emotion, dialogue, pace and others).
  **B: Learns from your corrections** compares each document with the documents you corrected and ticked **Use as an
  example for B**; the more examples, the more they count.
- **Correcting.** **Correct…** sets a document's role and tension yourself. The correction is kept with the project (in
  its own data, not in the text) and stays when the document changes; it is shown as "corrected by you".
- **Refresh after edits** measures a document again when its text changed; **Analyze Draft** measures everything anew.
- **Export CSV…** saves the analysis as a table, **Export PNG…** the graph as a picture.

The values are estimates from words, not a judgment of the story: a quiet scene can be the strongest of a book. Like the
other writing tools, the Story Arc Analyzer is a built-in part and can be switched off in the Add-on Manager.

### Name Generator

**Edit > Writing Tools > Name Generator…** makes names for characters.

1. Tick the lists for the **forenames** (62 origins from Europe, the Americas, Asia and Africa, for example English, American, Irish and Irish Gaelic, German, Austrian, Swiss, Dutch, French, French Canadian, Italian, Spanish, Mexican, Portuguese, Brazilian, Danish, Swedish, Norwegian, Finnish, Icelandic, Polish, Czech, Hungarian, Russian, Greek, Turkish, Hebrew, Arabic, Persian, Indian, Japanese, Chinese, Korean, Yoruba, Swahili and Zulu; there are no Scottish or Welsh lists yet). The **surnames** come from the same list as the forename, or untick **The list of the forename** and choose other lists (an Italian forename with an Irish surname).
2. Choose **Gender**, **Number of names**, and what to **Show** (full name, forename only, surname only, initials and surname). **With a middle name** adds a second forename.
3. **Fine-tuning**: **common ↔ rare** picks from the most common names (left) or the rare ones (right); this works with the lists marked *by frequency* (for example American, Swedish, Hungarian, Hebrew), which carry how often each name occurs. **Alliteration** gives that share of the names a surname with the forename's first letter (Peter Parker); **Double surnames** joins two surnames with a hyphen. **Forename starts with** / **Surname starts with** limit the names to those beginning with these letters.
4. Click **Generate Names**. Select names and click **Copy** (all names when none is selected) or **Insert in Text** (also by double-click) to put them at the cursor of the editor.

Women get the women's form of a surname where a language has one (Polish *Kowalska*, Czech *Nováková*, Russian *Иванова*). Japanese, Chinese, Korean, Hungarian and Vietnamese names show the family name first. Some lists are in their own script (Russian, Greek, Hebrew, Arabic and others); their names in the list say which.

**Add Own List…** turns a text file with one name per line into a list of your own (forenames, female or male forenames, or surnames). Choose the list and click **Remove Own List** to delete it. The name lists come from the open-source project *Faker* (MIT license); they are lists of names in use, not checked historical name lists.

### Scratch Pad

The scratch pad holds notes outside every project: ideas while another project is open, quotes copied from a web page, a picture of a part of the screen. Open it with **Window > Scratch Pad** (**Alt+Shift+Return**).

- **+** starts a note (the arrow beside it: formatted or plain text). The title above the text is the note's name. **−** deletes the selected note.
- Formatted notes take **bold**, *italics* and underlining (buttons or **Ctrl+B / I / U**) and pictures: paste a picture, or click the **camera** to take a picture of a part of the screen. The camera is there for formatted notes only.
- Everything is saved by itself as you type. If a note cannot be saved (a full disk, a notes folder that is gone), the status line says so and the note stays open with its text: another note, a new note or another notes folder opens only once it is saved, and a window offers **Copy Text** and **Try Again**. If the program ends while a note cannot be saved, its text goes into the emergency folder *~/.local/share/{{APP}}/Emergency* (0.65).
- **Send to Project** lists every open project, also those open in other {{APP}} windows. For each: **New Document in the Research Folder**, **New Document in** a folder of your choice, or **Add to the End of** a text document. Formatting and pictures come along. The note stays in the scratch pad until you delete it.

The notes are ordinary files in a folder, normally *Documents/{{APP}} Scratch Pad* (plain text as .txt, formatted notes as .html with their pictures in the hidden sub-folder *.images*). Choose another folder, the kind of new notes, and whether the scratch pad stays above other windows under **File > Options > General > Scratch Pad**. Notes changed elsewhere (another {{APP}} window, a synced folder) show up at once.

**From every program.** The shortcut in the program works while {{APP}} has the keyboard. To open the scratch pad from any program, let the desktop start {{APP}} with `--scratch-pad`: in KDE, **System Settings > Keyboard > Shortcuts > Add New > Command or Script**, enter the command shown under **File > Options > Keyboard** (button **Copy Command**), and press the keys you want. The scratch pad then opens on its own, without a project window, and sends notes to whichever projects are open. If {{APP}} was added to the application menu (**Help > Add to Application Menu**), the menu entry also has the action **Scratch Pad**.

**The camera** takes the picture with KDE's screenshot program *Spectacle* when it is installed (needed under Wayland, where programs may not read the screen themselves): drag over the part you want. Without Spectacle, on X11, {{APP}} shows the screen and you drag over the part; **Esc** cancels, **Enter** takes the whole screen.

### Speech Transcription

Speak instead of typing: **Speech Transcription** (a built-in part since 0.100.0) writes down what you say. Everything happens on this computer; nothing is sent anywhere while you speak.

**The engine.** Speech recognition runs in the **AI Engine**, a part of {{APP}} that its AI functions share (section 17). There is nothing to install. The cores and the time after which an unused model is freed are set for all AI functions together under **File > Options > General > AI Models**.

**Version 1.11 (with {{APP}} 0.100.0): record first, write the text afterwards.** There is no live transcription any more: the microphone button only **records**, and you start the writing of the text yourself, when it suits you (**Transcribe** in the recording's line, or **Transcribe All**). *Transcribe live* and *Write into the text as I speak* are gone from the options; **Insert at Cursor** stays. Settings of version 1.10 are switched over by themselves at the first start: the old model choice becomes the one model below, and the old model files are offered for removal under **File > Options > General > AI Models**.

**If something goes wrong.** A recording that cannot be written (the drive is full or was unplugged) or a microphone that stops delivering sound ends the recording with a message; what was recorded up to then is kept. If writing the text of a recording fails, no text is kept, the recording stays with its **Transcribe** button, and the message tells why. A recording is moved to the trash after its text is written only when the option is on, nothing failed and the text is not empty; if the trash cannot take it (a USB stick, a network drive), it is kept. You cannot start a recording while a text is being written: cancel the transcription first. **Cancel** stops the work at once.

**The model.** Speech recognition uses one model, **Whisper large-v3-turbo (q8_0)**, 874 MB (874,188,075 bytes), downloaded once from whisper.cpp's model files on Hugging Face (*https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/* (a fixed version of the files, not the newest)) and checked against its SHA-256 before it is used. It does not translate: speech stays in the language it was spoken in. Recording works without it; **Transcribe** is struck through while the model is missing, and a click opens the page **File > Options > Speech**, where **Download** fetches it. The page shows the progress; an interrupted download goes on where it stopped, and when one fails, the page says why. The list under **File > Options > General > AI Models** has the model, too; there it can be removed, and below the list are the model files of earlier versions, for you to remove.

**Another model.** With **Transcription Model...** under **File > Options > General > AI Models** you can choose a whisper.cpp model file of your own (a *ggml* file; English-only models are refused): **Choose Model File…**, and **Use the Standard Model** to go back. The file is checked first for its format, then by a test transcription of a short built-in recording in a process of its own, so a file that does not work is found without crashing {{APP}}; a bad file is refused with the reason. The check finds broken files, **not files made to do harm**: use only model files from sources you trust. The file stays where it is and counts only while its size and modification date are the same as when it was checked; if it changes, check it again. Your model is then used instead of large-v3-turbo. **Use the Standard Model**, or the part *Transcription Model* switched off in the Add-on Manager, brings large-v3-turbo back (download it when it is missing).

**Recording.** Choose **Edit > Writing Tools > Speech Transcription** (or press the microphone button; since 0.103.1 it is on a toolbar only when you put it there in **View > Toolbars > Customize Toolbars**). The inspector opens on its tab **Transcriptions** (the microphone, first in the inspector's row of buttons), and a new recording starts, named by date and time. Speak; press the button again to stop. The recording is kept as a sound file (WAV, about 1.9 MB per minute) beside the transcriptions and appears in the tab's list with a **Transcribe** button in its line. The arrow beside the button chooses the microphone.

**The transcriptions** are plain text files in a folder of their own, outside every project (normally *Documents/{{APP}} Transcriptions*), so your projects stay as they are. In the tab you can edit a transcription (saved by itself), rename it, copy the whole text to paste it wherever you need it, put it into your text with **Insert at Cursor** (the marked part of the transcription, or all of it when nothing is marked, goes to the cursor of the text you are editing, as one step for Undo), delete it (it goes to the desktop's trash), or open the folder. While a recording is written its text is read-only. If an edited transcription cannot be saved, it stays open (the status line says why); when a recording starts or the program ends meanwhile, its text goes into the emergency folder *~/.local/share/{{APP}}/Emergency* (0.65).

**Writing the text.** Writing the text costs a lot of computing power, so it starts only when you ask: **Transcribe** in a recording's line, or **Transcribe All** for every recording that has no text yet, one after the other. A bar shows the progress, and **Cancel** stops it (what was written so far stays; the recording keeps its **Transcribe** button). **Cancel** answers at once, also while the model is still loading or the recording is still being read; the window is never held back by it. A model file on a slow network drive is looked at in the background, so it cannot stall typing. The text then appears in the tab and can be edited. A recording is kept after its text is written unless you tick **Delete a recording once its text is written**; renaming or deleting a transcription takes its recording along. To write the text on another computer, choose a transcription folder that your sync program keeps the same on both. If the program ends while a text is written, the recording keeps its **Transcribe** button and can run again.

**Languages.** The **main language** is the language of the text; the **fallback** is another language you also speak (English or German, the languages of the program). The model of version 1.11 does not translate, so speech stays in the language it was spoken in, and the fallback language only helps to find the language of a piece. **Keep what was said beside a translation** adds the original in brackets after a translated piece (it takes longer). **Hint words**: names and words you use, so they are spelled your way.

**Other options.** **Compute on**: **Automatic** (a graphics card whose free memory holds the model, else the processor), the processor, or one of the graphics cards the AI engine found (NVIDIA, AMD and Intel through Vulkan; the list shows them once the engine has looked for them). The first time the page opens after the program starts, the list says *Checking ...* for a moment while the engine is loaded and the cards are looked for in the background. Version 1.9's fields for the processor threads and the time to free the model are gone: they are the program's one setting under **File > Options > General > AI Models**. **Accuracy**: *Careful* weighs several possible texts (beam search) and finds the language of each piece first, among your two languages: better, but slower. **Microphone**, **Sensitivity** (low for a noisy room, high for a quiet voice), **A pause that ends a piece**, **New paragraph after a pause of** (*never* switches it off), the **folder**, and under **Advanced**: leaving out text in silence and noise (whisper sometimes invents a line such as "Thank you for watching" there), and using the text before as context for the next piece.

---

### Translation Helper

Since 0.92.0 the add-on **Translation Helper** (version 2.4; its name was Translation and Proofreading up to 1.4) is a built-in part of {{APP}} (since 0.100.0 it comes inside every AppImage and every program update). It translates between English and German and checks the spelling and grammar of text in both, on your own computer: a text never leaves it. {{APP}} itself has no AI functions; this add-on works with language models. As a built-in part it can be switched off in the Add-on Manager but not removed.

- **This tool gives suggestions only. Its translations are not precise: check each one, which needs a working knowledge of both languages.** The same sentence stands at the top of the panel.
- **Where it is.** The tab **Translation Helper** in the inspector; its symbol, two speech bubbles with an A and a Chinese character, is the same in the menu and on the toolbar button (new in 0.112.0). The button **Window** in its settings opens it as a window of its own (settings across the top, your text on the left, the result on the right, the explanation across the bottom); **Inspector** in that window puts it back. The toolbar button and **Edit > Writing Tools > Translation Helper...** open the tab.
- **Four panes.** *Input* (one third of the panel), *Settings* (one sixth), *Output* (one third) and *Explanation* (one sixth); drag the dividers to change the sizes. **Ctrl + mouse wheel** makes the whole helper larger or smaller, with its buttons and lists; in the inspector the other tabs with one zoom go along (see *The inspector's own zoom*). The plain wheel scrolls.
- **While you type** the work starts when you pause (the pause is set in the options): one word gets its meanings by word class, **Similar** words by class and **Related words** (related forms, broader and narrower words of WordNet; the other languages use their Wiktionary dictionary, an optional download). More than one word is translated or proofread as the settings say. The Explanation pane shows what the tool is doing, with a progress bar; **Stop** ends the work at once, a new input or setting replaces it, and the loading of the model can be stopped too. Nothing is kept from one run to the next.
- **Settings.** The language of your text (or *Automatic*), the language of the result, the style (**Correct**: close to the text; **By meaning**: free and natural), the tone (**Formal**, **Informal**, **Novel**) and the task (**Proofreading**, **Translation** or **Automatic**: proofreading when the text is in the language of the result, else translation). The box **Context** (since version 2.1) lets the sentences around your text go along, see below. **Translate Back** puts the result in the input and translates it into the language of your text; **Undo** in the input brings your text back, and the next thing you type resets the languages. **Into Editor** puts the top result into the text at the cursor (a marked part is replaced; one undo step). **Copy** copies it.
- **Words.** A double click on a word shows its dictionary description in the Explanation pane. In the input a click that rests on a word for about a second shows similar words, and choosing one replaces the word. In the output of a single word a click on a colored word offers **Use this word**, which makes it the main result; in a sentence a click shows other words, and when the meaning changes the rest of the sentence is fitted to it.
- **Rules** (File > Options > Translation Helper): no em-dashes, American spelling (English output only), curly quotes (each language's own marks), three periods instead of the ellipsis character, and your own replacements.
- **The model** is chosen under File > Options > Translation Helper: **Hy-MT3 7B** (the standard model since version 2.1), **Hy-MT3 7B small** (the same model for computers and tablets with 8 GB of memory), **Qwen3 4B** or **Qwen3 1.7B**; it is downloaded once, checked, and then used without a connection. Nothing is downloaded by itself. The page has one line with one button **Download**, for the model you chose and what it still lacks. All four models and the dictionary of the other languages are in the list under File > Options > General > AI Models, where they can also be taken from a folder and removed. Hy-MT3 only translates, so download one of the two Qwen3 models as well if you want texts proofread; the page says which model translates and which one proofreads. The options also set the pause before the work starts and how long the model is kept. Models of earlier versions (OPUS-MT, CoEdIT) are no longer offered; their files are listed in the options with a button that removes them, and your settings of 1.6 are moved to the new ones when the add-on starts. The licenses of the models and data are in the tab **AI models** of the About window (the **Details...** link of the page opens it there).
- **Hy-MT3 7B**, made by Tencent for translating alone, keeps the meaning of a sentence far more often than the Qwen3 models: on the 90 German and English test sentences of the project, many of them idioms and other traps, it got the meaning of 6 wrong, its small size 7, Qwen3 4B 32 and Qwen3 1.7B 41 (counted by the project itself, not by an independent test). Mistakes still happen, so check every translation. What it needs:
  - A download of 5.1 GB and about 5.5 GB of free memory while it works. On a computer with four older processor cores a sentence took about 3 seconds, a long one up to 8.
  - Where that is too much, **Hy-MT3 7B small**: a download of 3.0 GB and about 3.5 GB of free memory. It translates almost as well and takes about half as long again. It is the standard model on a computer or tablet that has less than about 9 GB of memory altogether; with less than about 7 GB it is **Qwen3 1.7B**. The page says when your computer has too little for a model. With little memory free, close other programs first: a model that has to be read from the disk again and again becomes very slow.
  - Settings that fit: **Correct** with **Novel** or **Formal** keeps closest to the meaning; **By meaning** and **Informal** are freer and miss an idiom more often.
  - The **AI Engine** 1.4 or later (section 17, *The AI engines and their models*). While Hy-MT3 is chosen and the engine is missing or older, the page shows a line with the button that installs it.
  - A Qwen3 model for proofreading: a text to proofread goes to Qwen3 4B or Qwen3 1.7B, whichever you have downloaded. Without one the helper says so. Only one model is in the memory at a time, so changing between the two tasks loads the other model first.
- **If you already use a Qwen3 model**, it goes on working after the update until you download Hy-MT3; a line in the helper tells you about the new model. If you had chosen Qwen3 4B, it stays chosen. To stay with Qwen3 1.7B, choose it under File > Options > Translation Helper.
- **Context** (since version 2.1; on at the start). Hy-MT3 sees the sentences around the one it translates, so that it knows who and what is meant: *Sie war alt* becomes *It was old* for a lamp and *She was old* for a woman, and *The doctor came at six* becomes *Die Ärztin* when the next sentence says *she*. Untick the box for a list of sentences that have nothing to do with one another, or to have every part translated on its own. The box is gray while a Qwen3 model translates.
  - The sentences of your text in the helper are each other's context. When your text stands in the active editor too (because you copied it from there), the sentences before and after it there go along as well, up to about 40 words before it and 15 after it; the line under the result then says *Translated with the text around it*. They are not part of the result, and they do not leave your computer (with a translation server of your own, see below, they go to that computer of yours).
  - If the same words stand in several places of the document, the place nearest to the cursor counts. You can go on changing the text in the helper; its context stays.
  - The first translation of a passage takes a few seconds longer, because the sentences before it are translated too. When you change a sentence, the ones right after it are translated again.
- **Your own translation server** (since 0.110.0). A strong computer in your home can translate for a weaker one or for a tablet. The model then works on that computer's graphics card, which takes about half a second for a sentence instead of several, and the weak device needs neither the model nor its memory.
  - **On the strong computer** you run **Quillbinder Translation Server**, a small program of its own, for Linux as an AppImage. Its window has three steps: download the translation model (or take the file, if you have it already), open the firewall (a button does it; the system asks for your password), and connect your devices. Its symbol in the taskbar shows what it does: gray is off, green is ready, blinking blue is translating, yellow means that something is missing, red is a problem. Closing its window does not end it, **Quit** does. GNOME shows no such symbols by itself; there the window is made small instead of closed.
  - **On this device** open **File > Options > Translation Helper** and press **Set Up...** under **Translation server**. The server appears in the list here while it is on. Choose it and press **Connect**. The strong computer then asks whether you allow this device: press **Allow** there. If the list stays empty, type in the address that the server's window shows. Allow only a device that you are connecting at that moment; closing the question means no.
  - After that the box **Translate on my own server** is ticked, and the helper shows a blue line with the server's name as long as it translates there. **Turn Off** in that line goes back to the model on this computer.
  - **Always encrypted.** The connection is encrypted and each side checks the other's key every time, as with Live Sync; there is no way to use the server without that. Only devices that you allowed are let in, and only from your own network (or a VPN of yours). Neither side writes your text to a file. To take a device's access away, select it in the server's window and press **Remove...**.
  - **On the way.** You allow a device once. From then on the server knows it by its key, whatever network it comes from, and does not ask again. This device keeps all addresses of the server and tries them one after another, so it finds the server at home and also through a VPN that leads to your home network. Without a VPN the server cannot be reached from outside your home. Open the connection once while the VPN is on for the server's computer too, so that this device learns the address there; or type that address in under **Set Up... > Use Another Server...** (the server knows the device and asks nothing).
  - Proofreading and the lists for a single word stay on this computer; for proofreading you still need one of the Qwen3 models here.
  - If the server cannot be reached, the helper says so and does not switch to the local model by itself. The server frees its graphics card after ten minutes without work (you can change that), so that the first sentence after a break takes some seconds longer. It uses port 50574 (TCP), and UDP 5353 to be found.
- **Good to know.** Copy, Into Editor and Translate Back wait while the result of a changed text is on its way, so that they never give the result of the old text; the word menu of the output opens only on a result that is final. A model that is loading cannot be interrupted: Stop ends the work and the model finishes loading first (it stays loaded for the next input), and closing the program during a load waits for it. When you update from version 1.6 the two language lists are not carried over: the input language starts at *Automatic* and the output language at English. Old models of earlier versions (CoEdIT, OPUS-MT) are removed under File > Options > Translation Helper only after a question that lists them; a folder that is a link to another place is only unlinked.
- Models you downloaded with version 1.1 stay as they are. The add-on's own description is *addons/translation-proofreading/source/README.md* in {{APP}}'s source.

## 11. Snapshots

A snapshot is a saved copy of a document at a certain moment. Take one before a big rewrite:

- A document with at least one snapshot shows a folded corner (light and gray) at the top right of its icon in the binder.
- **Ctrl+5** takes a snapshot; **Ctrl+Shift+5** asks for a title.
- With **File > Options > General > Saving**, **File > Save** (**Ctrl+S**) takes a snapshot of every text you changed since the last File > Save (titled "Saved"); **File > Options > Behaviors > Snapshots** shows a short message in the status bar when snapshots are taken.
- In the inspector's snapshot tab you can **compare** a snapshot with the current text (additions are shown in color, deletions crossed out; choose whether to compare words, sentences, paragraphs, or characters), and **roll back** to it. Before rolling back, {{APP}} can take a snapshot of the current text, so nothing is lost. The snapshot is read first (0.65): one that cannot be read whole leaves the current text as it is, one that holds no text replaces it only after a second question, and when the snapshot of the current text was asked for but cannot be taken, nothing is rolled back. Rolling back is also the way to repair a document whose file is damaged or in another character encoding (it is shown read-only): the damaged file is kept as a copy in *settings/conflicts* first, and the inspector says where (0.81.1).
- **Project > Delete Old Snapshots…** (since 0.61.1, below Empty Trash) deletes every snapshot of the project, also those of documents in the Trash, to make the project smaller again. The texts stay as they are now; only their earlier versions go. A question first names how many snapshots there are, of how many documents, and how much space they take; this cannot be undone, so make a backup first (**File > Back Up**). The command is off while the project has no snapshots. In a project in Scrivener format the snapshots also leave the *.scriv* (with the save that follows at once); since 0.61.1 this is so as well for a single snapshot you delete in the inspector.

---

## 12. Focus mode

**F11** fills the screen with nothing but your text on a sheet of paper. Move the mouse to the bottom edge to show the control bar: zoom, paper width, background fade, typewriter scrolling, word count, and a small inspector with synopsis and notes. **Alt+Shift+Up / Down** moves to the previous or next document, **Ctrl+[** and **Ctrl+]** go back and forward through the documents you have looked at. The shortcuts of the Format and Insert menus (bold, styles, comments ...) work here as well. **Esc** or **F11** returns to the main window.

**File > Options > Behaviors > Focus Mode** chooses the screen it opens on (the current one, the primary one, or one by name), whether the main window gets out of the way (minimized while focus mode is open), and whether **Esc** closes it (**F11** always does).

The control bar is dark in every theme, so its buttons, the zoom list and their texts stay readable in light themes too (0.94.0). The colors of text, paper, and background come from the theme. To change them, for example to black on white or green on black, go to **File > Options > Appearance > Focus Mode**; the change shows at once, even while focus mode is open. A background picture can be set per project under **Project Settings > Special Folders**.

---

## 13. Compiling: making the manuscript

**File > Compile…** (**Ctrl+Shift+E**) puts everything in the Draft together into one file.

### The compile window

The compile window has **Compile For** at the top, the formats on the left, the section layouts in the middle, and the contents, metadata, options, and replacements on the right (four tabs with icons; hold the mouse over a tab for its name). The Formats column is at least as wide as its longest name; drag the lines between the three columns to make one wider, and the window keeps the widths for next time.

1. **Compile For**: the output format. Built in, with no other program needed: **Word Document (.docx)**, **PDF (.pdf)**, **E-book (.epub)**, and for scripts **Fountain** and **Final Draft**. PDF and OpenDocument through LibreOffice, EPUB through Pandoc, and Markdown appear as well if the matching plugin and program are installed (see below). Beside it: how many documents and about how many words will be compiled.
2. **Formats** (left), under **My Formats** and **Built-in Formats**: the compile format decides how the manuscript looks: fonts, line spacing, page size, margins, headers and footers, how chapters and scenes look, how styles, notes, and quotes come out. The built-in formats (*Manuscript (Times)*, *Manuscript (Courier)*, *Modern*, *Paperback (6 x 9 in)*, *E-book*, *Default (Editor Formatting)*, and *Outline (Synopses)*) cannot be changed; in a program of another language they show their names in that language (since 0.106.0; projects keep finding them by their English names, so a project moves between languages unchanged). The buttons below the list: **+** (duplicate the selected format to make your own version and edit it), the pencil (edit your own format), **-** (delete it), **Import...** and **Export...** (a *.qbformat* file to use on another computer or to give away; an imported format whose name is taken gets a number).
3. **Section Layouts** (middle): **Font** sets one font for the whole manuscript, or leaves it to the layouts ("Determined by Section Layout"). The table lists every section type of your project with the layout it gets in this format; choose another one in the list. **Paper** (since 0.112.0) is the size of the finished book or file: **The format's**, or any other one from the list; **All Papers…** opens the window with all three papers of the project (section 4, *Paper size and margins*). Below the table, a small picture shows how a section with the selected layout begins. **Assign Section Layouts...** opens a larger window with the section types on the left and pictures of all layouts of the format on the right. The built-in formats know the usual names of section types: in *Manuscript (Courier)*, for example, *Part* gets **Part Title**, *Chapter* gets **Chapter Heading**, and *Scene* or *Section* gets **Section Text**.
4. **Contents** (first tab): what is compiled, with the section type of each document and its layout. Choose a folder to compile only part of the Draft (for example one chapter), add front matter (title page) and back matter (acknowledgments). **The author's name** (0.94.0): the title page of the project templates reads "by" and the author's name. The first compile that writes a title page asks for that name (first and last name; it is kept with the Author Information in **File > Options > General**, so it is asked once); if you leave it empty, the "by" line is left out of the title page, in every format. The Author field of the compile window's Metadata tab, if it holds a name, is used for the compiled file instead. Untick a document to leave it out; this switches off its **Include in Compile** setting. **Add object sheets** puts a sheet for each object of the Objects tab (section 7) after the back matter: a heading per category (Characters, Locations ...), then each object with its fields; the button beside it chooses the categories. It is off at first.
5. **Metadata** (second tab): title, subtitle, author, language (for example *en-US*), subject, keywords, publisher, date, description, the cover of an e-book (a picture of the binder), and the book identifier. Empty fields take the project title, your name, and today's date. The details go into the PDF's document properties, the e-book, and the Word file; placeholders such as `<$projecttitle>` work here too.
6. **Options** (third tab): whether the text of folders is compiled.
7. **Replacements** (fourth tab): replacements of this project, made after those of the format, for example a name spelled one way in your drafts and another in the book. Each row can be switched on and off, and can be a regular expression, match case, or whole words only.
8. **Preview** shows the pages of the manuscript as a PDF in a window of its own, with the format and contents you chose, before anything is saved.

The font, the replacements, and the object sheets are kept with the project like the other choices (older versions of {{APP}} ignore them).

Click **Compile…**, choose where to save, and the finished file opens in your word processor or reader if you like. A window shows the progress ("12 of 148": the documents done and their total) with a **Cancel** button; **Esc** does the same. Cancel stops after the document being made: no file is made, a file of that name from before stays as it was (the new file is written under a temporary name beside it and moved into place only when it is whole), and a converter such as LibreOffice or Pandoc is stopped. The message line under the binder says that the compile was cancelled. **Save Settings** keeps the choices without compiling.

**Fonts and paragraph formatting set by hand.** With the format *Default (Editor Formatting)*, the compiled file keeps them all: fonts, sizes, colors, capitals, letter spacing, indents, spacing, line spacing, and tab stops. Every other format has a look of its own: it replaces font, size, indents, and spacing, and keeps text color, capitals, letter spacing, alignment, and tab stops.

### Editing a compile format

**Duplicate & Edit…** and **Edit…** open the format editor. The list on the left holds its pages:

- **Text**: font, size, line spacing, first line indent, space after paragraphs, justified text, the font and size of headings, bold headings. **Use the project's editor formatting** keeps the look of the editor instead.
- **Section Layouts**: the layouts of the format (add, duplicate, remove) with heading, prefix and suffix (`Chapter <$W:chapter>`), heading style and alignment, upper case, blank lines before the heading, text, synopsis, and notes, a new page, the separator before the section, no indent on the first paragraph. The preview shows how a section with this layout begins.
- **Assignments**: which layout each section type gets in this format.
- **Styles**: how a style of your project comes out in this format. **Add a style…**, then choose: **Keep its look**, **Change its look** (font, size, bold, italic, underline, small or all capitals, color, alignment, indents, space before and after, line spacing, text before and after it, upper case, start on a new page; a box that is half ticked, or "unchanged", leaves the style as it is), **Make it body text**, or **Leave the text out** (for example notes to yourself in a style of their own).
- **Page**: paper size and margins (a project can choose another size, see **Paper** in the compile window; the margins always come from here), mirror margins for books (inside and outside), headers and footers (left, center, right; placeholders such as `<$p>` for the page number and `<$projecttitle>`), header and footer on the first page and on pages where a chapter starts, chapters on a right-hand page, the first page number and its style (1, 2, 3 / i, ii, iii / I, II, III), the size of headers and footers.
  - **Header and footer** (since 0.112.0) says what happens on left-hand and right-hand pages: **The same on every page**; **Mirrored: inside and outside**, for books, like the mirrored margins (the fields are then called *inside* and *outside*: `<$p>` in **Footer outside** puts the page number on the right of a right-hand page and on the left of a left-hand page); or **Left texts on left-hand pages, right texts on right-hand pages** (for example the author on the left and the title on the right).
  - **Pages before the text** (since 0.112.0) are the front matter, a title page, and the table of contents. **Not counted, without header and footer**: the first page of the text is page 1 (or has the **First page number** you chose). **Numbered i, ii, iii**: they have their own numbers, and the text begins with page 1. **Counted like the text**: every page of the file is counted, as before 0.112.0. The text begins with the first document that is not in the front matter and does not have the layout *Title Page*; give that layout to other pages that you keep at the beginning of the Draft, such as a dedication. A few short pages before the table of contents are taken for pages before the text as well. If margins or headers are mirrored, page 1 is always a right-hand page; an empty page is put before it when it is needed. Formats made before 0.112.0 begin with page 1 on the first page of the text too, unless you had chosen another first page number.
  - Headers and footers stand in the middle of the top and bottom margins and do not move the text, as long as the margin has room for a line. Before 0.112.0, with margins of less than about 17 mm, the Word file made the margins larger.
- **Footnotes and Comments**: footnotes at the bottom of the page (in e-books: notes that pop up), at the end of each chapter, or at the end of the text (PDF and e-books; a Word file always has its footnotes at the bottom of the page), with the title of the notes and their size; inline annotations as comments or removed; linked comments as comments of the Word file; highlights removed.
- **Replacements**: text replaced in the compiled file only (your project stays as it is): on or off, case, whole words, regular expressions (`\1` to `\9` in "With").
- **Transformations**: straight or typographic quotes, dashes as hyphens, italics as underlining (the manuscript convention), several spaces as one, no spaces at the end of paragraphs, plain text without bold, italics, fonts, or colors.
- **Contents, PDF and E-book**: a table of contents (its title and how many heading levels), PDF bookmarks for the headings, clickable web links in the PDF, a file per section that starts on a new page in an e-book, and the table of contents as a page of the e-book as well.

Your formats are kept in *~/.local/share/{{APP}}/CompileFormats* and are available in every project.

### PDF

The built-in PDF output lays out the pages itself: footnotes at the bottom of the page where they are referenced (a long one goes on to the next page), headers and footers, chapters on right-hand pages if the format says so, headings kept with the text that follows, no single lines at the top or bottom of a page, a table of contents with page numbers that can be clicked, bookmarks for the headings in the reader's side panel, and clickable links. Fonts are embedded. Pictures keep the size they have in the text; a picture larger than the text area is made smaller to fit. Pictures and tables beside the text have the text flowing around them, as in the editor. A table goes on over as many pages as it needs, row by row, with its header rows at the top of each page.

### E-books

The built-in e-book output writes EPUB 3 (with a table of contents for older readers as well): a file per chapter, the headings in the reader's table of contents, footnotes as notes that pop up (or at the end of each chapter or of the book), pictures, and the cover from **Metadata…**. Tables keep their design; a picture with a caption is a figure (beside the text if it is there in the editor), and its description is the picture's alt text, which screen readers read. The book gets an identifier the first time it is compiled; it stays with the project, so a reader takes a new version for the same book. Readers choose their own fonts and page size, so page settings, headers, and footers do not apply.

### Word

The Word file uses named styles (Title, Subtitle, Heading 1 to 3, Quote, Centered, Caption, and your own paragraph and character styles), so its headings appear in Word's navigation pane. With **Include a table of contents**, a table of contents field is put at the start, and the file asks the word processor to update its fields when it is opened, which fills in the entries and page numbers. Word then asks whether you want to update the fields in this document: choose **Yes**. It says that they may refer to other files, but a compiled file refers to none. After **No**, only a note stands in place of the contents, until you right-click it and choose **Update Field**; so it is in a word processor that does not ask. Headers and footers, their size, mirrored pages, and the page numbers come from the **Page** settings of the format; pages before the text are a section of their own in the file, and the table of contents has a page of its own (since 0.112.0). Tables are Word tables with their lines, colors, merged cells, and header rows (repeated on every page in Word). A picture beside the text goes into a table of one cell without lines, together with its caption, so that Word and LibreOffice let the text flow around both; a picture's description is its alt text.

### Headings and placeholders

In a section layout, the heading can contain placeholders that Compile replaces:

| Placeholder | Result |
|-------------|--------|
| `<$n>` | 1, 2, 3 … |
| `<$w>` / `<$W>` / `<$WW>` | one, two … / One, Two … / ONE, TWO … |
| `<$R>` / `<$r>` | I, II, III … / i, ii, iii … |
| `<$L>` / `<$l>` | A, B, C … / a, b, c … |
| `<$n:name>` | a separate counter called *name* (works with every number style above) |
| `<$title>` | the document title |
| `<$projecttitle>` / `<$shorttitle>` | the project title / its first three words in capitals |
| `<$author>`, `<$forename>`, `<$surname>` | your name from **File > Options** or the project settings |
| `<$wc>` / `<$wc100>` / `<$wc1000>` | the word count, exact or rounded |
| `<$date>` / `<$year>` | today's date (yyyy-mm-dd) / the year |
| `<$p>` | the page number (headers and footers only) |
| `<$pages>` | the number of pages (headers and footers of PDF files and printouts; without the pages before the text, if they are not counted) |

Example: the heading `Chapter <$W:chapter>` becomes *Chapter One*, *Chapter Two*, and so on.

Placeholders can also be typed into the text itself (**Insert > Auto Number** and **Insert > Placeholders**). **Help > List of All Placeholders** lists them all; select rows and press **Ctrl+C** to copy them.

### Styles when compiling

The headings, Title, Subtitle, Block Quote, Centered, and Caption get their look from the compile format. Every other style brings its own formatting along (indents, spacing, alignment, font, color), in every compile format. With **Default (Editor Formatting)**, changes you made to the built-in styles are carried over as well. The **Styles** page of a format changes this for each style (see *Editing a compile format*).

### Notes when compiling

On the **Footnotes and Comments** page of a compile format you choose where footnotes go in a PDF or an e-book (bottom of the page, end of each chapter, end of the text), whether inline annotations become comments in the Word file or are removed, whether linked comments are kept, and whether highlights are removed. In a Word file, footnotes are always real footnotes at the bottom of the page.

### More output formats (plugins)

{{APP}} also comes with these formats. Each needs a program that is installed separately; PDF and EPUB through LibreOffice and Pandoc are an alternative to the built-in ones (they start from the Word file and look like it):

| Format | Needs |
|--------|-------|
| PDF (via LibreOffice) | LibreOffice (installed on most Ubuntu and Kubuntu systems) |
| OpenDocument Text (.odt, via LibreOffice) | LibreOffice |
| E-book (.epub, via Pandoc) | Pandoc (install "pandoc" in Discover) |
| Markdown (.md) | nothing |

**Help > Troubleshooting and Development > System Information** shows which formats are ready and which are missing a program. More formats can be added as add-ons (section 17).

### Compiling scripts

Two outputs are made for scripts and need no other program:

- **Fountain Screenplay (.fountain)**: a plain text file that Highland, Fade In, Beat, Trelby, and other screenwriting programs read.
- **Final Draft (.fdx)**: the file format of Final Draft, which most screenwriting programs can open as well.

In both, every paragraph keeps what it is (scene heading, action, character, parenthetical, dialogue, transition, shot); the other program lays the script out in its own way. Titles of folders and documents that the compile format adds become sections (Fountain) or act headings (Final Draft); text that is no script element becomes action. The project title and your name (File > Options) make the title page. Inline annotations become notes in a Fountain file and are left out of a Final Draft file.

For Word or PDF, choose the compile format **Default (Editor Formatting)**: it keeps the indents, capitals, and font of the elements as you see them in the editor. The other compile formats replace font and size but keep the indents.

---

## 14. Import and export

### Importing files

**File > Import > Files…** (**Ctrl+Shift+I**) adds text files (.txt, .md, .rtf, .docx, .odt; old Word files .doc with the add-on below), scripts (.fountain, .fdx), pictures, PDFs, audio and video, and other files to the binder. You can also drag files from the file manager into the binder. Text files become editable documents; pictures and PDFs are shown in the editor; audio and video play there with the add-on Media Playback (section 6). A file that cannot be copied into the project (a full disk, a file that cannot be read) is named in a message and is not added, so no empty item is left behind (0.92.0). Since 0.109.0 each file is read beside the window: a file that takes longer than a moment (a very long or a damaged one) shows a window that names it, with **Cancel**; the window stays responsive. **Cancel** imports neither that file nor the ones after it; what was imported before stays.

How files are read is set under **File > Options > Sharing > Import**: whether comments of Word, LibreOffice, and RTF files become inline annotations (otherwise they stay comments beside the text), whether footnotes become inline footnotes (the standard) or linked footnotes, whether the paragraph and character styles of the files are left out (the text gets the look of your project; bold, italic, notes, and links stay), the encoding of plain text files (automatic: UTF-8, else Windows Western), and whether *.html* files become text documents instead of web page documents.

Where the files go: select a folder in the binder to import into it (the files come last), or a document to put them right below it. The Draft takes text only; other files dropped there go to Research.

**Import and Split…** reads one long file and cuts it into many documents, for example at every line that contains only `#`, or at every double empty line. Since 0.94.0 it can also cut a .docx, .odt or .md file **at its headings**: Heading 1 becomes a folder, Heading 2 a folder or a document (you choose in the window), the text between headings becomes documents, and lower headings stay in the text. The window shows the binder that would result as a tree before you import. The title of a document that no heading names follows one rule, written in the window: the first line of its text that is not empty (shortened to 120 characters when it is longer), or "<file name> <number>" when **Use the first line of each section as its title** is off. A separator at the very end of the file, followed only by empty lines, makes no empty last document (since 0.109.2).

### Old Word files (.doc)

Word 97 to 2003 saved documents as *.doc* (templates *.dot*). They become text documents with the add-on **Word 97–2003 Import** (section 17); without it, a .doc file is added to the binder as it is, and you are told which add-on reads it. The add-on needs no other program. It keeps:

- the text, including Greek, Cyrillic, Asian scripts and the like;
- headings (Heading 1 to 6), title, subtitle, quotations and captions, which get the styles of your project; a paragraph style of the document that your project also has (same name) gets that style;
- bold, italic, underline, strikethrough, small and all capitals, superscript and subscript, highlighting; centered, right-aligned and justified paragraphs;
- bullet and numbered lists with their levels (the numbers themselves are made by {{APP}}, so "Chapter 1" numbering of headings is not taken over);
- tables, as a line per row with the cells separated by tabs;
- footnotes and endnotes (as footnotes), comments with the commented words (the author's name comes first in the comment);
- links, the result of fields (dates, page numbers as they were last shown), page and section breaks, line breaks;
- pictures in the text (JPEG, PNG, BMP, TIFF);
- in RTF projects also fonts, sizes, colors and indents set by hand (Markdown projects keep the look of the project, as with every import).

Left out: headers and footers, floating pictures and drawings, pictures in the old metafile formats (WMF, EMF), embedded objects, hidden text, and text deleted with tracked changes (inserted text stays). The text of text boxes is added at the end of the document. After the import a message names what was left out.

**File > Options > Sharing > Conversion** can make LibreOffice the first choice for *.doc* files (it also reads headers, drawings, and Word 6/95 files); when the chosen way fails, the other one is tried. Word 6.0 and Word 95 files, and files the add-on cannot read, are converted with LibreOffice when it is installed (on Ubuntu: `sudo apt install libreoffice-writer`); otherwise the message says so. Password-protected files must be opened and saved without the password first. A *.doc* file that is really an RTF file, a Word 2007 file (.docx) or a web page, as some programs saved them, is read as what it is, also without the add-on.

### Importing web pages

**File > Import > Web Page…** brings a page from the web into your project. The add-on **Web Page Import** (section 17) does the work; without it, the command tells you so.

1. Select the folder that should receive the page (otherwise it goes to **Research**).
2. Choose **File > Import > Web Page…**. If the clipboard holds a web address, it is already filled in; otherwise type or paste one.
3. Click **Load** (or press Enter). The page and its pictures are fetched, and the window shows what will be imported, with the number of words and pictures, the author, the site and the date.
4. Correct the **Title** if you like, check the choices below, and click **Import**.

**Only the article** keeps the text you came for and leaves out menus, adverts, cookie notices, share buttons, comment sections, and lists of other articles. {{APP}} finds the article the way reading tools do (the text with the most sentences, commas and the fewest links wins; names like "article" or "sidebar" in the page count for or against a part). If something is missing, untick it to take the whole page. **Pictures** fetches the pictures of the article (very large ones are made 1600 pixels wide). For a page from the internet, pictures are fetched only from public addresses: one that lies on your own computer or on a private network (even through a redirection) is left out, and the result tells how many. A page that itself comes from your own computer or network is fetched with all its pictures.

**Import as**:

- **Text document** (the standard): headings, paragraphs, quotations, lists, tables (a line per row), program code, captions, bold, italics and links become an ordinary document you can edit, annotate, split and compile.
- **Web page document**: a read-only copy of the article with its pictures, for reference. It is not counted or compiled.

**Viewing a web page document** (0.81.3). The editor shows the page as simple formatted text, with its address and two buttons above it. **Open Saved Page in Browser** shows the page as it was saved, in your web browser: {{APP}} puts a copy of it into your Downloads folder (*Quillbinder web pages/<title>*), because a browser installed as a sandboxed package (Firefox on Kubuntu, for example) cannot read {{APP}}'s own folders; the line below the buttons says where the copy is, and the next click replaces it. On Windows the copy is made in a temporary folder instead and removed when {{APP}} closes, so that nothing is written outside the program's folder. **Open Original Address** opens the page's address, so you see the page as it is today; the button is off when the page has no address. Web pages that Scrivener saved (one *.mht* file each) are shown the same way; a browser such as Firefox cannot open *.mht* files itself, so the copy is plain HTML with its pictures beside it.

Either way, the page's address becomes a **bookmark** of the document (inspector, Bookmarks), the page's short description becomes its **synopsis**, and the **notes** record the address, site, author, date of publication, and when you fetched it.

**Dragging a link** from a web browser onto a folder in the binder, onto the corkboard or into the outliner imports the page directly, with the choices you made last time in the window.

Good to know: the page is fetched as a browser would, but without running its scripts. Pages that build their text with a script often still carry it in their data, which is then used (without formatting and pictures; a message says so). Pages behind a login or a paywall give what they show to a visitor who is not logged in. Secure pages (https) need OpenSSL 3 on your system (part of every Ubuntu). A web address that leads to a PDF file is not imported this way: download the file and use **File > Import > Files…**.

**Scripts.** Fountain files (*.fountain*) and Final Draft files (*.fdx*) are imported as scripts: the paragraphs get the elements of your project's script format, the document is in script mode, and the title page of the file goes into the document's notes. Bold, italic, and underlined text, notes, and forced page breaks are kept; scene numbers, revision marks, and the two-column look of dual dialogue are not (the two speeches follow each other). **Import and Split…** with **Scene headings** cuts a script into one document per scene, named after its heading.

### Importing a Scrivener project

**File > Import > Scrivener Project…** reads a Scrivener 3 or 2 project (the *.scriv* folder; choose the *.scrivx* file inside it) and creates a new {{APP}} project from it. Scrivener's project is only read, never changed. Since 0.92.0 the report after the import also names every file that could not be copied (a picture, a PDF, an audio file, an index card's picture, a mind map), and such a file is not counted as imported; before, it was left out without a word.

The import brings over: the binder structure, texts, synopses, notes, labels, statuses, keywords, custom metadata, section types, include-in-compile flags, snapshots, comments and footnotes, inline annotations, research files (pictures, PDFs, and others), collections, project bookmarks, and targets. Compile settings are not imported; set them up once in the compile window. Choose whether the new project stores its text as Markdown or RTF.

Headings and styles: Scrivener marks styled text inside its files with codes such as `<$Scr_Ps::0><$Scr_H::2>`. They are not text; {{APP}} takes them out. A heading gets **Heading 1** to **Heading 6**, and a paragraph with one of Scrivener's paragraph styles gets the style of your project with the same name (**Title**, **Block Quote**; Scrivener's **Centered Text** becomes **Centered**). Since 0.81.3 text with one of Scrivener's character styles gets your project's character style of that name, and a Scrivener style your project has no style of that name for becomes a style of the project, with the look Scrivener gives it. Projects imported by versions before 0.14 kept the codes as text; {{APP}} takes them out when such a project opens and says so in the status bar. Project bookmarks were not imported before 0.14; to get them, import the Scrivener project again.

If something did not come across correctly, the original project is untouched and you can copy text from Scrivener directly.

### Working in Scrivener format

Instead of making a copy, {{APP}} can also work on a Scrivener 3 project itself, so that you can go on in Scrivener later (for example on another computer).

- **Opening**: **File > Open Project…** (**Open Other…** in the start window) and choose the *.scrivx* file inside the *.scriv* folder. The first time {{APP}} asks: **Work in Scrivener Format** (your changes are saved into the *.scriv*), **Convert…** (a {{APP}} project of its own is made from it, as with the import above), or **Cancel**. After that, the project opens without the question, also from **File > Open Recent**.
- **New projects**: choose **Format: Scrivener 3 project (.scriv)** in the New Project window.
- **Saving**: every save (also the automatic one) writes into the *.scriv*. Only what you changed is written; documents you did not touch keep the files Scrivener wrote. The window title says *(Scrivener format)*, and **File > Show Project in File Manager** and the backups take the *.scriv* folder.
- **Large projects** (since 0.60.5): the automatic save while you write puts only the texts, notes, and synopses you changed into the *.scriv* (and the binder, when it changed), so it stays short even with hundreds of thousands of words. Everything else, such as Scrivener's search index, snapshots, and pictures, follows when you switch to another program, use **File > Save** (**Ctrl+S**), or close the project; so before you open the project in Scrivener, close it here or switch to another program first.
- **One program at a time**: if Scrivener has the project open (or was not closed properly), {{APP}} says so and asks before opening it. Close the project in one program before you open it in the other. When the project was changed in Scrivener (or by a sync service) since you last had it open here, {{APP}} reads it again and tells you how many documents changed in the status bar; a document changed in Scrivener in the meantime is never overwritten with an older text.
- **Changed here too, and not in the *.scriv* yet** (since 0.111.0): this happens when the last save could not reach the *.scriv*, for example because its drive was not connected or Scrivener had it open. When the project was changed elsewhere as well before you open it here again, nothing is lost: a text, notes, or a synopsis changed only here stay as you left them and go into the *.scriv* with the next save, and so does a snapshot taken here. When a document was changed in both places, you see the version of the *.scriv*; yours becomes a **snapshot** of the document (notes and a synopsis become a file in the folder *settings/conflicts* of the working copy), and the notice **Other Versions Kept** names them. A title, a label, or a place in the binder that was changed only here follows the *.scriv*.

What goes into the *.scriv*: the binder, texts (as RTF, with their pictures), synopses, notes (also of pictures, PDFs, audio and video, since 0.81.3), labels, statuses, section types, **Include in Compile**, bookmarks (of the project and of each document, also to web addresses and files), project targets with the deadline, document targets, the writing history, the corkboard (each folder's arrangement and the places of freely placed cards), the title, author and language of the compiled file (in Scrivener's compile settings), snapshots, comments and footnotes, inline annotations and footnotes, paragraph and character styles, keywords, custom metadata fields and their values, collections, saved searches (search collections, since 0.90.0), the pictures of index cards (since 0.90.0), pictures, PDFs, audio and video, web pages, icons (by Scrivener's names; your own icons in its *Icons* folder), and mind maps (as an extra file beside the document's files, which Scrivener leaves alone). Everything is written in the form Scrivener 3 for Windows uses:

- Keywords, custom metadata and collections keep Scrivener's numbers and names (since 0.81.2), so they are the same in both programs.
- Styles (since 0.81.3): the styles of a text you change are marked in it as Scrivener marks them, so Scrivener shows the same styles. A style you made in {{APP}} is added to the Scrivener project's styles the first time a text uses it, with its look.
- Inline annotations and footnotes (since 0.81.3) stay inline, the annotations in their color (before, a text you changed gave them to Scrivener as linked comments and footnotes).
- Web pages (since 0.81.3): a page you saved in {{APP}} goes in as Scrivener's own saved web page (one *.mht* file with its pictures) and keeps its address. Other files Scrivener has no kind for go in as text documents that name the file, with the file beside them; {{APP}} reads them back as they were.
- Audio, video and web pages that versions before 0.81.2 turned into such text documents become Scrivener's own audio, video or web page documents again with the next save.
- Texts (since 0.90.0) are written back with everything Scrivener keeps in them: right indents below zero, lists with their numbering, the underlining of links, pictures linked to a file, fonts named by their face (such as *Cambria-BoldItalic*), and the place of a picture whose data is missing. Comments and footnotes keep their IDs, whether their box is folded, and their own formatting while you do not change them.
- The corkboard (since 0.90.0): cards you place freely keep their places in both programs. Scrivener keeps a place in card widths; {{APP}} turns it into its own card size, so the arrangement stays the same whatever size each program shows cards in. Each folder keeps its arrangement (freely placed or in a grid), as in Scrivener: choosing **Freeform** or the grid for a folder's corkboard is remembered for that folder.
- Labels and statuses (since 0.90.0): the default label and status of new documents, and the names Scrivener gives "No Label" and "No Status", stay as the project has them.
- Saved searches (since 0.90.0): a saved search of Scrivener is a search collection in {{APP}}, and a search collection you make or change goes into the *.scriv* as a saved search. Scrivener's list of recent search results stays Scrivener's own. Checked with a saved search for any of the words; how Scrivener names the other kinds (all words, the exact phrase, a regular expression, only documents included in or left out of the compile) was not seen in a real project yet, so a saved search of those kinds may come out in Scrivener as a search for all words. Where in the documents a search looks is not part of what goes across: a saved search read from Scrivener looks everywhere.
- The picture of an index card (since 0.90.0): a card that shows a picture instead of its synopsis keeps it in both programs; taking it off or putting one on in {{APP}} reaches Scrivener.

What stays on the {{APP}} side only (in a working copy in *~/.local/share/{{APP}}/ScrivenerProjects*): script formats, compile settings (but the title, author and language), objects (section 7), and the window layout; whatever the *.scriv* already has of these is left in it as it is.

The first time a Scrivener project is opened or imported, its binder shows the folders that were open in Scrivener and the documents selected there (0.90.0; {{APP}} never writes Scrivener's own window settings). The first time you open a project in Scrivener format with 0.81.2 or later, {{APP}} reads the *.scriv* again and joins the keywords, custom metadata, and collections of its working copy with the project's, so nothing you made with an older version is lost; the next save puts them into the *.scriv*. The first opening with 0.90.0 or later does the same for bookmarks, document targets, the deadline, the writing history and the corkboard.

If a save into the *.scriv* was cut off (a crash, a full disk) after new documents were written into the working copy, the next opening keeps those documents and says so; the next save puts them into the *.scriv*. Documents that were deleted in Scrivener stay deleted.

**File > Save As…** (**Ctrl+Shift+S**) saves the open project under another name or in another place, and it is how a project changes its format. In the dialog, type the name and choose the place; the **file type** decides the format: *Scrivener 3 Project (\*.scriv)* or *{{APP}} Project (\*.qbx)* (a name that ends in *.scriv* or *.qbx* decides by itself). A project is a folder: the program makes it from the name (*Name.scriv*, or *Name.quillbinder* with *Name.qbx* inside). A name that exists already is refused.

- From then on the window works on the new project, and every later save goes there. The project's title is the name you typed. Changes you had not saved yet go into the new project only.
- The original stays on disk as it was at that moment (keep it as a copy or delete it); it is also in **File > Open Recent**, below the new project. Its lock file is removed when the window leaves it, and the new project gets its own.
- The new project is a project of its own, with its own **backups**: it starts a new series, and the backups made so far stay with the original (section 14, Backups). A project in Scrivener format gets a new identifier in its *.scrivx* for this.
- The new project is shared by nobody, also when the original is a shared one (since 0.114.0; before, **Share This Project...** and **Put on the Server...** could refuse it). What Live Sync has not sent yet is in the text of both; the recovery drafts stay with the original.
- Save As works the same from one format to the same format (a new name or place) and to the other one (the switch that the menu "Project Format" made until 0.92).

**File > Export > Scrivener Project…** writes a **copy** in Scrivener format, and the entry below it in the same menu, **{{APP}} Project…**, a copy in {{APP}}'s own format; both leave the window on the original: nothing changes in the project you work on (before 0.93.0 these were "Save a Copy as ..." in the menu "Project Format").

### Exporting documents

**File > Export > Files…** saves the selected documents for other programs. Use Compile for a finished manuscript; use Export to hand individual documents to someone, or to keep a copy outside {{APP}}.

1. In the binder, select the documents and folders to export.
2. Choose **File > Export > Files…**.
3. **Export text files as**: Rich Text (.rtf), Word (.docx), Markdown (.md), plain text (.txt), Fountain or Final Draft (for scripts, Fountain is preselected). Pictures, PDF files, web pages, audio and video are exported as they are; the format then only counts for their notes.
4. **Metadata**: **Export metadata** writes a text file beside each document, "*name* (metadata).txt", with its title, kind, label, status, keywords, include in compile, section type, word count, target, dates of creation and change, custom metadata, and bookmarks. **Export synopses** adds the synopsis to it (or writes "*name* (synopsis).txt" when the metadata is not exported).
5. **Options**: **Include subdocuments** (folders become folders), **Export notes** ("*name* (notes)" in the format of step 3; plain text for scripts), **Export comments and inline annotations** (untick to hand over the clean text; the commented words stay, footnotes always stay), **Export snapshots** (a folder "*name* (snapshots)" with one file per snapshot, named by date and title).
6. **Location**: the folder to save in. When several documents are selected, they go into a new folder whose name you give (the project's title is proposed; if the folder exists, a number is added).
7. Click **Export**. The folder opens in the file manager.

The choices are remembered for the next export.

The quick way: **drag documents out of the binder** into the file manager or onto the desktop. Text documents are saved as RTF files (or Word, Markdown, or plain text: **File > Options > Behaviors**), pictures and other files as they are, and a folder becomes a folder with its documents inside. If the file manager asks whether to move or copy, either is fine: the documents stay in your project.

### Compare and transfer: a Word or LibreOffice file and the project

When a manuscript comes back from an editor, or you went on working on it in Word or LibreOffice, **File > Compare and Transfer > Compare with File…** finds what differs between that file and your project and takes over the side you choose.

1. Choose the file: a Word file (*.docx*) or a LibreOffice file (*.odt*). Old Word files (*.doc*), RTF, plain text, and Markdown files can be compared too, but only read: their text can go into the project; the file itself cannot be changed.
2. {{APP}} compares the file with **what Compile makes of the project**, not with the whole project: the documents of the compile group (the Draft, unless another group is chosen in the compile window) that have **Include in Compile**, in the order of the binder. Front and back matter, the Research folder, and documents left out of Compile do not count. If less than 65 % of the file's text is found in it, {{APP}} says so and asks whether to compare anyway (**Compare Anyway**); the file may belong to another project, or Compile leaves out what the file has. A word counts as found when it lies in a run of four words that the compiled text has too, so a few changed words do not make a file unrelated.
3. The window **Compare and Transfer** shows the differences. Choose the side that is updated:
   - **Update the project from the file**: the changes are made in your documents. Before that, every changed document gets a snapshot, "Before Compare and Transfer (*file name*)" (**Documents > Snapshots**), so you can always go back. Text that is only in the file becomes a new document (named after its heading in the file), placed after the document before it.
   - **Update the file from the project**: the file you chose stays as it is. {{APP}} writes a copy beside it, "*name* (Quillbinder).docx" (with a number when that name is taken). In a Word file every change is a **tracked change** by the author "Quillbinder": open the copy in Word or LibreOffice and accept or reject each change there (in Word on the Review tab; in LibreOffice with Edit, Track Changes, Manage). A LibreOffice copy (*.odt*) gets the changes directly, without marks.
4. In the view, **green** text comes in, **red** struck-through text goes, and **blue** text gets the other side's bold, italic, or underline. Gray paragraphs are unchanged text around a change, to show where it is. Each place has a link **take** or **skip**; a click switches it.
5. Click **Transfer ... into the Project** or **Write ... into a Copy of the File**. A message tells what was done; for the file, **Open the File** opens the copy.

**By Chapter** (**File > Compare and Transfer > By Chapter**, also a tick box in the window) lists the documents on the left, each with a tick box and what differs ("2 place(s)", "only in the file", "not in the file"). Untick a document to leave it as it is; a click shows its changes on the right. Without By Chapter, all changes are shown one below the other.

**Step by Step** (**File > Compare and Transfer > Step by Step**, also in the window) shows one change at a time: **Take** or **Skip** it, or go **Back**. At the end the window says how many changes will be taken; then click Transfer. Both choices are remembered for the next time.

What is compared: the words, and bold, italic, and underline. Each paragraph of the file is matched with the document that has its words, so a scene is found also where it was moved in the file (it is then marked "in another place in the file"; the order of the binder is not changed). Headings of the file that are not text of a document, such as the chapter headings made by Compile, are not compared.

What is ticked at first: every change inside a document. Text that is only on one side is ticked when it has at least 100 words (a new chapter of the file becomes a new document; a scene missing from the file is added to the copy). A whole document is never moved to the Trash, and a whole part is never taken out of the file, unless you tick it.

Limits: new paragraphs take the look of the paragraph next to them. Text in tables is compared like other paragraphs (a table itself is never taken out), and fields count with the text they show. Headers and footers, text boxes, and the text of the file's footnotes and comments are not compared and stay as they are; comments and footnotes of the project stay in the project and are not written into the file. If the file was changed after the comparison, the copy is not written; compare again.

### Printing

**File > Print Current Document…** (**Ctrl+P**) prints what the current editor shows:

- **A text** (one document, or several in the combined text): the text with its formatting and pictures, the title of each document above its text, and footnotes at the bottom of the page. With the keyboard in a copyholder, the copyholder's document is printed.
- **The corkboard**: the index cards in the order shown, as many on a sheet as fit (with lines to cut along), or one card on each sheet for index card stock.
- **The outliner**: the rows and columns as the outliner shows them, with the column titles at the top of every page.
- **A picture** (as large as the page allows), **a PDF file** (its pages), or **a web page** (its text).

The print window chooses the printer, the pages, and the number of copies. **Selection** prints only the selected text, or only the selected index cards or outliner rows. To save the printout as a PDF file instead, choose **Print to File (PDF)** as the printer.

**File > Print Preview** shows the pages first; the printer button of the preview prints them, **Close** (or **Esc**) closes the preview.

**File > Print Settings…** decides how things go on paper. The window opens at the tab for what the editor shows; **Preview…** shows the result before you click **OK**. The settings belong to the project; tick **Use these settings for new projects as well** to make them the standard for new projects.

- **Page**: the paper in your printer, with its size, orientation, and margins. It is one of the three papers of the project; **All Papers…** (since 0.112.0) opens the window that shows them together (section 4, *Paper size and margins*). Below that, the header and footer, each with a left, a center, and a right part. Placeholders: `<$title>` (what is printed), `<$projecttitle>`, `<$author>`, `<$date>`, `<$p>` (the page number), and `<$pages>` (the number of pages). Untick **Header and footer on the first page as well** for a clean first page.
- **Text**: what is printed with the text (the title of each document, the synopsis below it, the document notes after the text, comments and inline annotations as notes at the bottom of the page, footnotes at the end of the text instead of the bottom of each page, highlights); the fonts (as in the editor, or **One font** of your choice); and the line spacing (as in the editor, single, 1.5 lines, or double, with room for corrections). Script documents keep their script layout.
- **Index Cards**: the card size (3 x 5 in, 4 x 6 in, 5 x 8 in, A7, A6, or a size of your own), as many cards on a sheet as fit or one card on each sheet, what each card shows (title, synopsis, the first lines of the text when there is no synopsis, pictures, the label color as a stripe at the top, status, keywords, the lines of an index card, a line around each card), and the font.
- **Outliner**: the synopses (as the outliner shows them, always, or never), also the rows inside closed groups, the column titles at the top of every page, a line between rows, a dot of the label color, and the font. With many columns, **Landscape** on the **Page** tab gives them more room.

Print Current Document prints a document as you work on it. For a finished manuscript with the look of a compile format, compile it (section 13) and print the PDF or Word file.

---

## 15. Backups

{{APP}} makes a backup (a ZIP file of the whole project) every time you close a project, and keeps the last 25 per project (since 0.95; an installation of an earlier version keeps the number it had, five at first). Change this under **File > Options > Backup**, where you can also choose the backup folder (best on another drive, or a folder your sync program copies).

**No second backup of the same (since 0.114.0).** {{APP}} makes a backup by itself only when something has changed since the last one: a text, a note, a title, a setting of the project. A project that you only opened, looked at, and closed gets none, and neither does a **File > Save** with nothing to save. How the window looks (its size, the text you had open) does not count as a change. The program looks every time whether that last backup is still in the backup folder, whole and complete, and makes a new one when it is not. **Back Up Now** and **Back Up To...** always make one.

**The fonts of a project lie beside its backups (since 0.114.0).** A project that you share can carry the font files that its texts use (section 21), and these are often much larger than the texts. They no longer lie in every single backup. They lie once in the backup folder, in the folder *Quillbinder fonts #K7T2M* with the project's ID, and the backups leave them out. In an encrypted project they are encrypted there as well. Please leave this folder where it is: **Restore From Backup** puts the fonts back from it. When a backup comes to another place without the folder, no text is missing; the message after the restore names the fonts that are, and the texts show in them again on a device that has them. {{APP}} deletes a font there by itself when no backup needs it any more. When the fonts cannot be written there, and in **Back Up To...**, they are in the backup itself.

**Which backups stay (since 0.111.0).** Of each project the newest ones stay, as many as the number says, and beside them one backup of each day (the last one) for 30 days. So a day with many backups no longer pushes out those of the days before. The others are deleted when a new backup is made. **0** (the field shows "all") means no limit: nothing is ever deleted. The date and time in a backup's name count, in the time of your computer.

**Several devices, one backup folder (since 0.111.0).** When several of your devices save into the same folder (on a network drive, or in a folder that a sync program copies), each device counts and deletes only its own backups. The name of a backup therefore ends with a short code of the device that made it, four characters after an "@" (*My Novel #K7T2M bak 2026-12-26 15-40-00 @R4PX.zip*). {{APP}} makes the code once for each installation. A backup without such a code (made by an earlier version) counts as the device's own, as before. **Restore From Backup** lists the backups of all your devices. When you no longer use a device, delete its backups by hand: no other device does.

Since 0.91 the backups of all projects are straight in the backup folder, each named after its project with the date and time. Since 0.92.0 the name also carries the project's **ID**, five characters after a "#" (*My Novel #K7T2M bak 2026-11-20 15-40-00.zip*). The ID belongs to the project, not to the computer: it is the same on every computer the project is opened on, and it stays when you rename the project or move its folder. The backups of a project are the files that carry its title and its ID, and only they (of these, since 0.111.0, the ones this device made) are counted and cleaned up for it, so two projects with the same title keep their own backups and their own number kept. A copy or a new project the program makes itself is a project of its own with its own ID: **File > Save As…** and the {{APP}} Project entry of **File > Export**, a project restored with **Restore From Backup** (it also gets a title of its own), and a project made from a template of your own. A copy made outside the program (a folder you copied by hand, a backup you unpacked by hand) has the ID of its original: give such a copy a title of its own. Since 0.109.0 {{APP}} notices such a copy when you open it while the original folder is still on this computer with the same ID: the copy gets an ID of its own, and a message says so; a folder you moved or renamed keeps its ID. **An encrypted project's backups** (0.109.0) are named without its title, *Encrypted project #K7T2M bak 2026-12-20 15-40-00.zip*, so that the backup folder or a cloud does not show it; when a project is encrypted, its project file is renamed to *project.qbx* for the same reason. The folder keeps the name you gave it: choose one that tells nothing if that matters to you. A project in Scrivener format takes its ID from the identifier Scrivener keeps in the *.scrivx*. If your backup folder is in the OneDrive of an organization, its administrator may have forbidden "#" in file names; OneDrive for home allows it. Backups made by a version before 0.92.0 have no ID in their name: they are never deleted by the clean-up, **Restore From Backup** still lists them, and you delete them yourself when you no longer need them. When you change a project's title, the backups made under the old title stay until you delete them. Versions 0.70 to 0.90 kept each project's backups in a folder of its own inside the backup folder (*My Novel 1a2b3c4d*); such a folder is left as it is, nothing is added or deleted there any more, and **Restore From Backup** still lists its backups. A backup runs beside the window: after a moment a progress window shows how far it is and can cancel it. Who has the project open (the lock file with the computer's and the login's name) is not in the backup.

- With **Back up with each manual save** (**File > Options > Backup**), every **File > Save** (**Ctrl+S**) makes a backup as well. Two backups within the same second get a number ("... (2)"). When that backup cannot be made, is incomplete, or has to wait outside the backup folder, a notice beside the text says so (0.92.0; before, only the status bar did, for a few seconds). Your text is saved either way. The notice comes once per cause until you quit the program; the status bar says it at every save.
- **The message line** shows short messages one at a time, for 5 seconds (10 with a link) or until you click it; others wait. Since 0.103.1 it is the right part of the bottom line, under the inspector; while the inspector is hidden, it is under the binder. Add-ons use it too (for example "Model unloaded, RAM usage minimal" when Translation Helper or Speech Transcription freed its model after it was not used for a while). While an AI model is unloaded or loaded, also at the first load, the bottom line says "Model change in progress" until the new model is ready; when a model is not loaded because it would not fit into the memory, that line says why (see **File > Options > General > AI Models**). While the inspector is hidden, the line under the binder shows these two texts; it takes no room there while it is empty. **Help > Troubleshooting and Development > System Information** names the memory the program holds.
- **Parts that are switched off.** **Edit > Writing Tools** lists "Translation Helper" and "Speech Transcription" while that part is switched off or missing; each shows a notice with a button that opens **Help > Add-ons and Updates > Add-on Manager**.
- **File > Back Up > Back Up Now** makes a backup immediately. Since 0.94.0 the success is told in the message line under the binder ("Backup saved." with the link **Show Folder**, which opens the folder of the backup; the tooltip names the file; a message with a link stays 10 seconds); no box waits for OK. A box comes only when something failed, or when the backup is made but some files could not be read or an older backup could not be deleted.
- **A backup that a shutdown or a kill command kept from being made** is noted and made at the next opening (0.81). Since 0.93.0 the note stays until that backup is made (in the backup folder, or waiting beside it as described above): an opening whose backup fails leaves the note for the next opening. **An older backup that the clean-up cannot delete** (a file that is locked or protected) stays, and a message names the file and the reason once; delete it by hand. While you write on, this message is a small notice beside the text that takes no keys.
- **Back Up To…** saves a backup wherever you choose, for example on a USB stick. It has everything in one file, the fonts, too. When it does not fit there, a message says how much it needs and how much is free (0.111.0).
- **Restore From Backup…** (0.70) lists the backups of the open project with their date, size and whether they are complete; choose one and **Restore and Open**: it is unpacked into a new folder beside the project, *… (restored 2026-11-10 14-03)*, its title says "(restored …)", and it opens there. The project you had open is not changed. **Another Backup File...** (0.113.0) in the same window restores a backup that is not in the list, for example one from another device or from a USB stick. The command also works when no project is open: it asks for the file at once, and the project goes into the folder in which you made the last one. The list holds the backups with this project's ID, those without an ID (made before 0.92.0) and those of another project of the same title; the file name in the list shows which is which, so nothing gets out of reach. Since 0.93.0 it also lists the backups that wait in the program's own work folder (made while the backup folder could not be reached; the next backup into the backup folder puts them there): they are marked "waiting (not yet in the backup folder)" and are restored in the same way. Since 0.81 a restore of any size works (backups of 2 GB and more, files of more than 1 GB such as videos, more than 65,535 files), every file is checked as it is written, a restore that does not fit on the drive is not started, a progress window can cancel it, and when files cannot be restored the message names each of them with the reason (a full disk, a damaged entry). Since 0.93.0 the message has three forms: **restored** (everything is there), **restored incompletely** (headed so, with a warning sign, the files that are missing named with the reason: look at the restored project before you rely on it) and **not restored**; and when the restored project's title could not be marked "(restored …)" the message says so.
- **Move Old Backups Into the Backup Folder…** (0.93) is in the menu only while there is something for it to do: when the open project has backups that versions 0.70 to 0.90 kept in a folder of their own inside the backup folder (*My Novel 1a2b3c4d*). It moves them into the backup folder itself, under their names, so that they lie with the others. It asks first and says how many there are; a backup whose name is already in the backup folder is never overwritten and stays where it was; the report tells what was moved and what was left (with the reason), and the old folder is removed when nothing is left in it. These backups have no ID in their name, so the clean-up never counts or deletes them, as before; **Restore From Backup** lists them in either place.
- **Show Backup Folder** opens the backup folder.

**Where a backup is put together (since 0.90.3).** (While an encrypted backup is made or restored, this folder holds its content unencrypted for a moment. Only you can read the folder; what a crash leaves there is removed at the next start, and if something cannot be removed, a message names the file.) A backup is packed and checked in a folder of the program's own, *~/.local/share/{{APP}}/backup-work*, and only the finished file is put into the backup folder, in one step and under its final name: moved there when both folders are on the same drive, otherwise copied straight to its final name and compared with the original. So a backup folder that a sync program watches, or that is on a USB stick or a network drive, never holds a half-written backup or a temporary file, and a backup that was cut off never looks like a finished one. (Before 0.90.3 the backup was written inside the backup folder as *… .zip.part* and renamed there.) The work folder is empty between backups, apart from a small note of the backup folder it serves.

**How long a backup takes.** A project is made of many small files. Since 0.112.0 {{APP}} reads and packs several files at the same time, so a backup is done sooner, above all on a computer with a virus scanner, which looks into every file before a program may read it. The first backup after many changes can still take a little longer than the next ones, because the scanner has not seen these files yet. The finished backup is always read back and checked before an older one is deleted.

**When the backup folder is out of reach** (a drive that is not plugged in, a folder that cannot be made or written), the backup is made all the same and waits in the work folder. A message says so and names both folders, and the next backup of the project puts the waiting backups in place before its own. The same ones wait as stay in the backup folder. When you choose another backup folder, the next backup takes this project's waiting ones there (0.111.0). **Back Up To…** into a folder that cannot be written just says so with the reason; choose another folder.

**When a drive is nearly full (since 0.111.0).** Your text goes first: a backup never takes the last room of a drive. 2 GB stay free on it, or a tenth of the drive when that is less (a small USB stick). When the drive of the backup folder has less, no more backups are put there and no older backup is deleted. If the system's drive has room, the new backup waits in the program's work folder, as for a folder that is out of reach; else no backup is made. You get one warning that names the folder and what you can do: choose another backup folder under **File > Options > Backup**, or delete old backups by hand. It does not come back at every backup; it comes again when there was room in between, or after the next start of the program. Closing a project and quitting go on as usual. A backup is put together in the program's work folder first, so that drive needs room for it for a moment too.

**Copies made by a sync program.** Only files named as {{APP}} names its backups (*Title #K7T2M bak 2026-11-20 07-56-13 @R4PX.zip*, before 0.111.0 without the "@R4PX", with "(2)" or "(incomplete)" where it applies) count as backups and can be deleted by the clean-up. Other files in a project's backup folder are left alone and do not count: for example the copies a sync program makes when it has trouble with a file (*… -MyComputer-safeBackup-0001.zip*, *… (conflicted copy).zip*), or a copy you made by hand. (Before 0.90.3 such copies counted as backups of their date, and several of them could push the real older backups out.) **Restore From Backup…** still lists them, so you can restore from a copy; delete copies you do not need yourself.

Large projects (more than 4 GB, for example with audio and video) are backed up correctly as well (since version 0.20). A file that cannot be read (for example because of its permissions, or a file of a synced folder that is not on this computer yet), or that ends too early while it is read (0.112.0), is left out; the backup is still made, but it is named *… (incomplete).zip*, a message names the files that are missing (also for the automatic backups when a project opens or closes, 0.65), and no older backup is deleted for it: the number of backups to keep counts complete backups only. Which backups are the oldest is told by the date and time in their names, so renaming the project changes nothing about which ones are kept (0.81; before, a new title that sorts before the old one made every new backup count as the oldest, and it was deleted at once). After the clean-up the program checks that the new backup is still there. Of incomplete backups, the newest ones up to the number to keep stay (0.81). A folder in the project that is a link to a folder elsewhere is backed up with its files (0.81); a link that points nowhere, or back into the project, makes the backup incomplete. If the program is ended by a signal (a shutdown that does not wait, a kill command) while **Make a backup when a project is closed** is on, there is no time for the backup; the next time the project opens, the backup is made and the status bar says so (0.81). The project is saved before every backup; if that save fails (a full disk, a folder that cannot be written), no backup is made and a message says why, so a backup never lacks your latest changes without your knowing. The backup of a project in Scrivener format holds the *.scriv* and, beside it, the working copy of {{APP}} (*… - working copy of {{APP}}*), with the keywords, styles, objects, and other things that only {{APP}} knows.

**To restore a backup by hand** (for example on another computer): open the backup folder, unpack the ZIP file (right-click > Extract), and open the project in it with **File > Open Project**. Fonts of the project that lie beside the backups (see above) are not in it; the texts are whole without them.

### Check and Clean Up

**Project > Check and Clean Up...** (since 0.114.0, below Delete Old Snapshots) looks through the open project, its snapshots, everything that {{APP}} or a sync program put aside, and its backups. **First it only looks: nothing is changed, moved, or deleted, neither in the project nor in the backups.** It answers three questions: which sentences stand only in an old copy, what takes up space, and whether every file of the project can be read.

The first page names the places it looks into: the project and your backup folder. **Look in Another Folder, Too...** adds one more, for example the folder with the backups on your NAS, or a drive with old copies of the project. That folder is only read, and it does not become your backup folder. **Look** starts. A large project with many backups takes from some seconds to some minutes, longer when the backups lie on a network drive or online only in a cloud (then the cloud's program downloads them); **Stop** ends it at any time.

- **Overview** lists what lies in the project's folder, with number and size, and what of it could go: pictures that no text shows any more, fonts that nothing uses, copies made by a sync program, leftovers of interrupted work, window layouts that no computer has used for a year. Click a line to read what it is. Texts, notes, mind maps, objects, and research files always stay.
- **Old Passages** is the list of sentences that stand in a backup, a snapshot, or another old copy, and nowhere in the project any more, neither in another document nor in the Trash. Each entry names the document, the day on which the project last had the passage, and the newest copy that has it. A passage that you moved to another document is not in the list, nor one in which only spaces or quotation marks changed. At first the list shows only passages without anything like them in the project; an earlier wording of a sentence that is still there is hidden, because it is a guess that it is one. Clear **Only passages without anything like them in the project** to see these, too. You can search in the passages, copy a text from the lower part, and open the document with **Show the Document**.
- **Backups and Copies** lists every backup of this project, also those with an earlier title, from another device, or from before the project was encrypted, which the normal clean-up never counts. For each it says how many sentences it has that the project does not have, and whether it would stay by this rule: the newest ten, the last one of each day for 30 days, of each month for a year, and of each year for good. A backup that cannot be opened stays, and the list says why. When its key is not on this device, **Open More Backups...** asks for the six words of the recovery sheet, or for the key file from before 0.113 with its passphrase.
- **Files** names every file of the project that cannot be read, that is missing, or that no document of the binder belongs to.

**Copy the Numbers** and **Save the Numbers...** give you the sizes, counts, and dates as text, for example for a question about {{APP}}. No title, no file name, and no sentence of yours is in it.

**Clean Up...** leads to the page where you choose what goes. It has a tick wherever something could go: pictures and fonts that nothing uses, copies made by a sync program, other versions that were kept aside, leftovers, old window layouts, and the backups that the rule above does not keep. For the snapshots there are three choices: all stay, the newest three of each document and those with a title of your own stay, or none stays. **Only the Newest Three of This Folder Stay** is for a computer whose project also lies on your NAS. A backup that is the only place of a picture or another file has no tick, and the list says so. Nothing happens before you press **Clean Up...** there and say yes to the question. Then {{APP}} goes on in this order:

1. It makes a backup, reads it, and compares it with the project, file by file.
2. Every sentence that stands only in an old copy goes into the project's own collection, **Old Passages**. It is read again from the drive before anything else happens.
3. The files go into a folder beside the backups, *Quillbinder put aside #...*. Nothing is deleted.
4. The project and everything that was put aside is read once more. If a single sentence is neither in the project nor in the collection, or a file cannot be read, all files go back by themselves.

**Stop** brings everything back at any time. When the program or the computer stops in the middle, the next opening of the project brings the files back and says so.

**Earlier Cleanups...** lists what was put aside. **Undo the Cleanup...** brings it all back to where it was; a file that has taken its place meanwhile is not written over. **Delete for Good...** makes the space on the drive free. Before it deletes, {{APP}} reads the files once more and keeps every sentence that only they have. After 30 days {{APP}} asks whether you still need them; without an answer nothing is deleted.

The passages of the collection stay in the list **Old Passages**, where you can search them. **Put It Into a New Document** makes a document of a passage in the Research folder. **Delete From the Collection...** takes one away for good; a later cleanup does not bring it back. The collection is part of the project: it is encrypted with it, and it goes to your other devices with Live Sync.

**A shared project** (Live Sync, or a project on your NAS): its texts, pictures, and snapshots belong to all devices and stay. What goes is what belongs to this computer alone: its backups, other versions kept aside, copies of the project file made by a sync program, leftovers. The collection has to be on the device that hosts the project first; while that device cannot be reached, nothing is put aside. A shared project that also lies in the folder of a sync program is not cleaned up: take it out of that folder first.

A project in Scrivener format is looked through in its working copy, and so are its backups; the *.scriv* itself is not touched, and its pictures and snapshots stay.

### Encrypted projects and backups

**What it is.** Under **File > Options > Encryption**, {{APP}} can lock the files of a project and its backups, so that only your own devices, and those that you let in, open them. The format is OpenPGP, which GnuPG, Gpg4win, and Kleopatra know as well. It is off until you switch it on for a project. **Help > Encryption of Projects** explains it on one page, and its button **Decrypt a Project...** makes a readable copy. (Encryption came with 0.99.0; since 0.113.0 every project has a key of its own.)

**A key for every project, and a key for every device.** Every encrypted project has a key of its own: whoever can open one of your projects cannot open the others by it. You never see this key, type no passphrase for it, and copy it nowhere. Every device has a key of its own, too. It makes that key by itself and keeps it in the system's key store (KWallet or the Secret Service), or under the Quillbinder PIN if you chose that (section 21). When a device is let into a project, the project's key is locked once more, for this one device, and laid into the project. From then on the device opens the project by itself.

**Switching it on.** The two switches belong to the open project. **Encrypted project** locks every file of the project on its own (texts, notes, the project file, snapshots, kept versions, pictures and media, settings), and all its backups. **Encrypted backups** locks the backups alone; it is the one for a project in Scrivener's format, whose files Scrivener has to be able to open. Tick one of them and press **OK**; the recovery sheet comes first, then a window shows the progress. If the computer stops in the middle, every file is either the old or the new one, the project still opens, and the next opening finishes the work. Unticking the switch decrypts the files again.

**The recovery sheet.** Every encrypted project has a sheet of its own: a number, such as *3F7A-21C0*, and six words. The words open the project and its backups on any device, without any other key. **Print...** puts them on paper, or you write them by hand, the number too. They are shown only this once and are saved nowhere, not even in the program. **I Have the Words on Paper** asks for two of them, and only then is anything encrypted. Keep the paper where you keep other important papers, not beside the computer, and do not photograph it. The list **Encrypted projects on this device** has the number of each project's sheet, so you know which paper belongs to which project, and when you have tested its words last.

- **Test the Words...** says whether the words on your paper are the right ones. Nothing changes by it.
- **New Recovery Words...** gives the project a new sheet, for example when the paper is lost or somebody has seen it. The old words open none of the backups made from then on; they still open the older ones.

**Letting a device in.** Choose **Join a Project...** on the new device, in the menu of the **Live Sync** button (section 21). A device that has access asks you whether you allow it, and whether it is one of your own devices or somebody else's. Your own devices may let in others and take their access away. Somebody else's device lets in nobody, unless you tick **It may let in others**. If none of your devices is at hand, the six words let in a device of your own: **Type the Six Words...**. A project that you do not share, for example one in the folder of a sync program or on a USB stick, asks for the six words once on every new device; from then on the device opens it by itself.

**Devices...** lists who has access to the open project: the device, whose it is, since when, and which device let it in. **Remove...** takes the access away: the project gets a new key, and its files are encrypted once more, which can take a while with a large project; everybody can go on writing meanwhile. What the removed device has read or copied before stays on it. Nothing can take that back. A device cannot remove itself; do that on another one. When you set a device to **None** in **Hosted Projects...** (section 21), its access is taken away in the same way.

**A project from before 0.113** goes on as it did, with your one key and its passphrase, for as long as you like. **Change Over...** on the page gives it a key and a sheet of its own. First the old version is put aside as a complete copy of the project's folder, and a backup is made, opened again, and compared. Then you get the sheet, every file is encrypted with the new key, and the new version is compared with the old one; the numbers of documents and words before and after are shown, and the folder with the backup. When the project is shared by Live Sync, all its devices have to be on, with {{APP}} 0.113 or later, and up to date; they get the new key at the same moment. If anything goes wrong, the old version is complete, and a message names its folder. Open a few of your texts and look whether everything is there; then **Delete the Old Version...** removes the copy. Backups from before the change open only with the old keys: keep the USB stick and the paper with the recovery passphrase for as long as you keep those backups.

**Your key from before version 0.113** has a group of its own on the page. Only projects and backups that were encrypted before 0.113 need it. **Import Keys** takes it from the key folder (*Quillbinder Keys yyyy-mm-dd*, on your USB stick): choose the folder, and type the passphrase once. **Import a Key File** takes a single key file (only version 4 keys on Curve25519; other kinds are refused with a message). **Export Keys** writes the folder again from this device, and **Forget the passphrase on this device** removes the remembered passphrase from the key store and locks the key until you type it again. While a project is open, its key stays unlocked until the project is closed. The system's key store may take long to answer, for example while it asks for the password of your wallet. When {{APP}} must wait for it, a note with **Stop waiting** appears inside its window after a moment, never in front of the window in which your system asks for the password.

**An encrypted backup** is a ZIP file named *Encrypted project #K7T2M bak 2026-12-29 09-30-00 @R4PX.zip*, without the project's title (a project of which only the backups are encrypted keeps its title in the name). It holds three files: *README.txt*, which says how to open it, the locked recovery key, and *backup.zip.gpg*, the project. **Restore From Backup** opens it with this device's access, or with the six words of the sheet that the project had when the backup was made. Backups made before you switched the encryption on stay as they were, in plain form. The number of backups to keep counts both kinds. Since 0.114.0 the files of an encrypted project are packed before they are encrypted, so the project and its backups take about as much room as without encryption; a file from before gets smaller when it is saved the next time. Backups of projects from before 0.113 are *.zip.gpg* files and open with your old key.

**The check of an encrypted backup.** After a backup is written, {{APP}} decrypts it again and compares it with the ZIP file when this device can open it. When it cannot (a project from before 0.113 with **Encrypted backups** on, whose passphrase was never asked here), the check is only that the file is whole; it cannot tell a changed byte. For a project in Scrivener's format, **Encrypted backups** is a setting of each computer: switch it on on every computer that makes backups of it.

**When a project does not open.** On a device without access, {{APP}} says so and offers what helps: the six words of the sheet, a question to your other devices when the project is shared, or, for a project from before 0.113, **Import Keys** and the passphrase. Nothing in the project is changed. If the small file *encryption.json* cannot be read, or is missing while the project file is encrypted, the project is not opened and no backup of it is made until the file is back (take it from a backup or from your sync program's history). A damaged file is named, its document stays empty and is never written over, and the rest opens. Versions of {{APP}} before 0.113 cannot open a project that has a key of its own, and change nothing in it.

**Rules that keep an encrypted project encrypted.** **Save As** makes an encrypted project with a key and a recovery sheet of its own, so whoever has access to the one does not get the other with it (the copy of a project from before 0.113 keeps your one key). An encrypted project cannot be saved in Scrivener's format; switch the encryption off first. **Encrypted project** cannot be switched on or off while the project is shared by Live Sync, or while another computer or another {{APP}} window has it open. While it is open, pictures, PDF files, and media are shown from unlocked copies in a private folder in the computer's memory, which goes when the project is closed; the temporary files of a compile preview, of a compile through another program, of a picture dropped on a sheet, and of an export for dragging go there, too.

**What encryption protects, and what it does not.** It protects the files on the disk, in backups, and in copies: someone who gets a stolen laptop, a copied stick, or the files of a sync service sees only locked files. It does not protect a project while it is open (the text is in the computer's memory and can be on the clipboard), nor from somebody who sits at your device while {{APP}} can open the project there: lock your screen. What you print, compile, or export is not encrypted. **If all devices with access and the recovery sheet are lost, the text is gone: there is no back door.**

**What an encrypted project still shows.** The names of the files and folders inside it (they are numbers), their sizes and times, and the names of the devices that have access. The project's own folder carries its name; rename it to something neutral if the title itself must not show. A crash report of an encrypted project names neither its title nor its folder. Conflict copies, the copies of an interrupted save, and the emergency copy (**Save Texts Elsewhere**, and what is written when {{APP}} cannot save) are named by the document's number or by the date, not by a title. The program's handwriting learning keeps nothing while an encrypted project is open. **Turning the encryption on does not take back what was already kept in plain form**: the earlier versions in the history of a sync service, older plain backups (delete them yourself when you want them gone), and the copies in your Downloads folder made by **Open Saved Page** stay as they were.

**Opening your files without {{APP}}.** You do not depend on the program. The *README.txt* in every encrypted backup, and **Help > Encryption of Projects**, chapter 5, have the commands that open a backup or a whole project with GnuPG alone and the six words, on Windows and on Linux. The backup is the simpler way: it is one file. For a project from before 0.113, import *my-key-secret.asc* from the key folder first (`gpg --import my-key-secret.asc`, or in Kleopatra File > Import), then decrypt the *.zip.gpg* file (`gpg --output backup.zip --decrypt backup.zip.gpg`, or File > Decrypt/Verify). The recovery key, *recovery-key-secret.asc*, opens the same files with the recovery passphrase. On a tablet the way out is a PC: copy the backup there.

---

## 16. Options

**File > Options** (**Ctrl+,**) has a row of icons at the top for the sections, a list of pages (or tabs) on the left, the options on the right. Since 0.109.0 a search field above the icons finds a setting by its words (for example *backup folder*): it lists every setting whose text holds them, with its section and page, and choosing one shows it. **Help > Find Command** offers the same search for words that name a setting. Nothing changes until you click **OK** or **Apply**. At the bottom left, **Manage** exports the profile in use to a file and imports one (**Export Profile...**, **Import Profile...**, for example to take your settings to another computer; an older file of options (*.qboptions*) can be imported as a profile; see "Profiles" below), opens **Manage Profiles...**, saves the current look as a theme file (a file that is there is replaced only when the new one was written completely; if the write fails, the old file stays as it was and the message says so), and lists the themes; **Defaults** sets every option back to the standard (your recent projects, your own themes, layouts, toolbars, and shortcuts stay).

**Where each option is kept.** Point at an option to see where its value is kept: its tool tip says whether the open project keeps it or the program keeps it for all projects, and whether that place is **fixed** (a setting only the program can hold, such as the language) or **depends on the setting** **Settings for** at the top (and, on the Appearance page, **Show and change the look of**). (0.90.1 showed a green P or a blue A before every option; 0.90.2 leaves that to the tool tip.) On a small screen the pages scroll, so OK, Cancel, and Apply stay in view.

Since 0.70 the window opens for **All projects** (the program's settings); choose **This project** at the top to set something for the open project only. A project's own settings can make saving safer but never less safe: the shorter autosave delay counts, a backup the program makes stays on, the larger number of backups is kept, and the automatic quit is the program's alone. The latest save comes 10 seconds after a change at most, whatever the autosave delay.

- **General**: **Startup** (reopen the last project, the desktop's file dialogs, the **Language** of the program, from the next start: English or Deutsch (since 0.108.0 the program has these two languages only; the manual, the quick start guide and the welcome project follow the language; the first start takes the language of the system when it is German, else English, and the first-start page offers the same list); **Group the digits of large numbers**: word counts, targets, and statistics with a separator between the thousands, as your system writes numbers (44,825 or 44.825), or 44825 when unticked; numbers, the decimal mark and dates always follow your system's format, whatever the program's language (since 0.106.2: an English program on a German system writes 44.825 and 14.12.26)); **Saving** (autosave interval, the number of recent projects, snapshots with each File > Save); **AI Models** (one place for every AI function: Speech Transcription, Translation Helper, Read Aloud and Handwriting: **CPU cores for the AI**, by default three quarters of the cores rounded down with at least one left free for the system (4 cores: 3, 6: 4, 8: 6; one core: that one; since 0.104.0, before: on 6 cores or fewer the cores minus one), with a **Default** button, which Read Aloud's Qwen3-TTS follows too since 0.104.0 (with the AI Engine 1.3; before, it always took half of the cores); **Unload a model after [10] minutes unused**; **Energy-saving mode: the smallest models and no graphics card** (since 0.104.0; see *On battery* below); and a line with the memory in use: the computer's RAM, each graphics card the engine reports, and the loaded models with their sizes. Below them is the list of the models and voices of every function, the one place to download, take from a folder and remove them (see *The list of the models*, section 17). Both settings belong to this computer, not to a project. The rule: a model that is not used for that time is unloaded. Before a model loads, when more than half of the memory it goes into is in use (by everything on the computer), Quillbinder's model that was unused longest is unloaded first; when the new model would still bring that memory over 80 %, it is not loaded, the message line under the inspector says why, and the function offers the next smaller model or the processor instead. When the system itself reports a shortage of memory, models that are not in use are unloaded at once. The AI's work runs at a low priority, so that the computer stays usable. **On battery** (since 0.104.0): when an AI function starts while a laptop runs on battery, or the laptop is unplugged while an AI model is loaded, a small window says so, once each time the computer goes on battery, with **Energy-Saving Mode** and **Continue**. The energy-saving mode makes the AI functions use the smallest model they have (Read Aloud reads with its small voice, Pocket TTS or else Phonon, instead of Qwen3-TTS; Speech Transcription has one model and only leaves the graphics card) and no graphics card; what runs at that moment goes on as it is. The bottom line says when the mode begins and when it ends: it ends by itself when the computer is plugged in again, it can be switched here by hand, and it is off at every start. A computer without a battery never shows the window.); **Handwriting** (its own page, see *Handwriting* below); **Author Information** (your name, address, phone, and email for title pages, used by the placeholders `<$author>`, `<$street>`, `<$city>`, `<$state>`, `<$zip>`, `<$country>`, `<$phone>`, `<$email>`, `<$address>`); the options of the writing tools (**Scratch Pad**); **Shared Templates** (a further folder of project templates, for example one synchronized between your computers; its templates appear in File > New Project); **Citations** (the program **Format > Bibliography/Citations...** starts, for example Zotero or JabRef); **Separators** (what goes between merged documents and between scratch pad notes added to a document: a single return, an empty line, a page break, nothing, or your own text); **Automatic Quit** (save and close after a number of minutes without key or mouse input); **Warnings** (**Show Internal Log Console** shows the program's messages of this session, **Reset All Warnings** asks again the questions answered with "Don't ask again").
- **Editing**: **Options** (reload the editors' last zoom, the default text zoom of each area, centimeters or inches and the step of the ruler, the Insert key for overtype, a date format of your own for Insert > Current Date, what the live count shows, inline annotations without color, comments and footnotes that stop before punctuation, a block insertion point); **Formatting** (the formatting and styles of new projects); **Revisions** (the five colors of Format > Revision Mode, from the shared palette).
- **Behaviors**: **Document Links** (where document links open, back-links); **Double-Clicking** (a double-click on the corkboard makes a card); **Dragging & Dropping** (documents dropped onto text documents, the format of text dragged to other programs); **Focus Mode** (screen, main window out of the way, Esc); **Folders & Files** (folders open as a corkboard; a text with subdocuments opens like a folder); **Playback** of audio and video (section 6); **Quick Reference** (panels reopen with their project); **Return Key** (Return ends editing a synopsis; Return makes a new card or row); **Snapshots** (a message when snapshots are taken).
- **Appearance**: the theme, and eleven parts of the window (General Interface, Binder, Focus Mode, Corkboard, Index Cards, Inspector & Notes, Main Editor, Outliner, Combined Text, Target Progress Bars, Textual Marks), each with its options, fonts, and colors, and **Standard Colors** (since 0.95: the six labels new projects start with, the six colors of the text color palette and of the highlight palette, and the colors the two buttons start with; **Defaults** gives the program's standard back; existing projects keep their labels). See "Themes, colors, and fonts" below. **General Interface** also has the full path of the project in the title bar and the size of the toolbar icons.
- **Corrections**: corrections while typing (section 4) and **Spelling** (the dictionary, words with numbers, the underline, the personal word list).
- **Keyboard**: the shortcut of every command (section 19).
- **Sharing**: **Import** (comments, footnotes, styles, the encoding of plain text, HTML files; section 14), **Export** (the file format and notes of File > Export > Files), **Conversion** (how *.doc* files are read).
- **Backup**: when to back up (on opening, on closing, with each File > Save), how many backups to keep (a new installation starts with the newest 25; the field holds only the number, the words stand around it: "Keep the newest [25] backups of each project"; 0 = no limit), and where. Beside the newest ones, one backup of each day stays for 30 days (section 15).
- **Read Aloud** (since 0.100.0 a top point of its own; before, a page under General), with the pages **Voice** and **Pronunciation**: see *Read Aloud* below. The row of icons at the top of File > Options has twelve points; its icons and cells are a little smaller than before and the row scrolls sideways when the window is narrower than the row (small screens, the small interface, tablets).
- **Extras**, for {{APP}}'s own additions: **Mind Map** (the options of the boards, the shape and look of new notes, the background of boards without a color of their own in light and in dark themes, the size of icons on notes and lines), **Objects** (whether new projects get your own object templates or the standard ones), **Crash Reports** (after how many seconds without an answer a freeze report is written, how many reports are kept).
- **Speech** (Speech Transcription): the model, the device, languages, microphone and pauses (see section 10, *Speech Transcription*). Writing tools of later add-ons may bring a section of their own as well.

Other windows of the program can open the options at a page, for example the Playback page from the media player.

The parts of the program and add-ons by others have a window of their own: **Help > Add-ons and Updates > Add-on Manager…** (section 17). The compile formats and writing tools that are there, and the plugin folders, are in **Help > Troubleshooting and Development > System Information**.

Project-specific settings (labels, status, section types, the look of the text, custom metadata, special folders, title and author for compiling) are under **Project > Project Settings**.

### Settings for one project

At the top of **File > Options**, **Settings for:** chooses where what you change is kept:

- **All projects (the program)**: the program's settings, for every project. This is where the window opens.
- **This project**: the open project keeps what you change here as a setting of its own (in *settings/options.ini* of its folder). It applies while that project is open; whatever the project does not set comes from the program's settings. The window's title says "Options: This Project", and the line under the choice says how many settings of its own the project has (click the number to see them). **Use Program Settings** removes them all; the program's settings apply to the project again. A change made outside the options, for example a shortcut changed in the keyboard window or a toolbar arranged, goes to the project when the project already has its own value for it, and to the program otherwise.

A few settings belong to the program only and are not shown for a project: the recent projects, reopening the last project, the desktop's file dialogs, the places of windows and the layouts, the crash report times, and the look for new projects. A project's look has always been its own: the **Appearance** page shows the open project's look or the look for new projects (**Show and change the look of** at its top); with **This project** chosen above, it shows the project's look only. **Defaults** and **Manage > Import Profile…** work on the program's settings only, so choose **All projects** for them.

**Which settings come first** (**General > Startup**, for all projects): ticked (the standard), a project's own settings come first and the program fills in the rest. Unticked, the program's settings always apply: projects' own settings are not used (they stay in the projects for later), and every project shows the look for new projects.

**Project > Save Project Settings to File…** includes the project's own options (the section **Options of This Project**), so they can be taken to another project.

### Themes, colors, and fonts

A theme sets the colors, and if it wants the fonts, of every area of the window. Choose one under **View > Themes**, or with the theme button of the Themes toolbar (switch the toolbar on under **View > Toolbars**); the change takes effect at once, without a restart. Nine themes are built in:

| Theme | Look |
|-------|------|
| Shelin's Dark Theme | dark window and binder, a warm paper with black text, Cinzel for the titles of the combined text (since 0.95; stands at the top of the list and can be deleted in Manage Themes; it then stays away after updates) |
| Default (Follow the Desktop) | the colors of your desktop (the KDE color scheme) |
| Light | light gray window, white paper |
| Dark Mode | dark gray, with dark index cards |
| Sepia | warm cream and brown |
| Slate | gray window, white paper on a gray desk |
| Midnight | dark blue with an amber accent |
| Ocean | light blue-green |
| High Contrast | white and yellow on black |

In a program of another language the built-in themes show their names in that language (since 0.106.0); Shelin's Dark Theme keeps its name.

Add-ons can bring more themes (the add-on "Extra themes" has Northern Night, Forest, Graphite, Warm Paper, and Rose Dawn).

**The theme button** (0.90.2, changed in 0.91 and 0.94). One button, **Theme**, on the Themes toolbar, which is off at first (**View > Toolbars > Themes** shows it; before 0.94 four buttons and a list took a third of the main toolbar). Its menu lists:

- **Light** and **Dark**: a click shows that theme at once, as it is.
- **My Look 1** and **My Look 2** keep two looks of your own. Choosing an empty one (it says *empty* in the menu) saves the look you see now (the theme with every color and font you changed on top of it) in it; choosing a filled one brings its look back. **Save the Current Look as My Look 1** and **...as My Look 2**, at the end of the menu, save the look you see now there (they ask before they replace a look). The two looks are ordinary themes: they are in the list below and under **View > Themes**, where they can also be exported or deleted (a deleted one leaves its entry empty).
- **All themes**, below, the one in use checked. Choosing one does what **View > Themes** does: the open project and new projects use it, and the question whether to keep your own changes on top comes as before.
- **Your own look is never lost by a choice.** The menu shows a theme as it is, so what you see really changes. If colors or fonts of your own lie on top of the theme shown, they would be lost by that, so they are saved first: into an empty My Look without a question (the status bar says where), and when both hold a look, {{APP}} asks whether to save in My Look 1, in My Look 2, or to switch without saving.

Like every toolbar control, the theme button can be moved or taken away under **View > Toolbars > Customize Toolbars**, and the whole Themes toolbar can be switched on or off under **View > Toolbars**.

**The page in dark themes** (0.70). The standard page of {{APP}} is a light olive paper beside a gray desk. With a dark theme, the page is a very dark gray with white text instead (or the theme's own dark page, if it has one), so a dark theme does not leave a bright page in a dark frame. A page color you chose yourself (right-click > Appearance, or File > Options > Appearance) stays in every theme.

**Changing colors and fonts.** **File > Options > Appearance** (or **View > Themes > Colors and Fonts…**) lists the parts of the window on the left. Each shows its options, its fonts, and its colors (a click on a color shows the shared palette: the label colors, the six standard colors, and **Other...**):

| Part | Fonts | Colors |
|------|-------|--------|
| General Interface | menus, buttons, and panels | window, Inspector Background (the inspector's lists and text fields), alternate rows, text, buttons, selection, links, tool tips, borders, grayed-out text |
| Binder | binder | background, titles |
| Focus Mode | (none) | background, paper, text |
| Corkboard | (none) | corkboard, status stamp |
| Index Cards | card titles, card text | index card, title, text, line under the title, ruled lines |
| Inspector & Notes | synopsis | Inspector Strips (the tab row, the headings), labels, synopsis card and text, notes and their text |
| Main Editor | header bar title | paper, text, the space beside the text column, the desk around the pages (only shown in page view), the header bar (normal, active editor, locked in place) |
| Outliner | outliner | background, alternate rows, text |
| Combined Text | titles in the combined text | (none) |
| Target Progress Bars | (none) | session, draft, target reached |
| Textual Marks | (none) | links in the text, search hits, spelling underline, the marks of Show Invisibles |

**Every project keeps its own look.** The theme of the binder, editor, corkboard, outliner, inspector, and focus mode, your own colors and fonts for them, the text column width, and the border beside the text belong to the project: changing them in one project leaves the others as they are, and an update of {{APP}} never changes how an existing project looks. The list **Show and change the look of** at the top of **File > Options > Appearance** chooses whose look the page shows and changes: **This project** (the open one; chosen first) or **New projects** (the look a new project starts with). Switching between the two keeps what you changed in each until you press **Apply** or **OK**. The colors of menus and panels (**General Interface**) and the font of menus, buttons, and panels are the same in every project. A project opened for the first time by version 0.40.2 or later keeps the look it had until then. **View > Themes** sets the theme of the open project and of new projects at once.

**Right-click menus.** Wherever you right-click, the menu has an **Appearance** submenu with the colors and fonts of what is under the mouse: on the text and on the paper beside it the paper, the text, the space beside the column, links, search hits, the spelling underline, the column width, and the border; on the header bar above an editor its colors and font; in the binder its background, titles, font, indentation, and label colors; on the corkboard the cork, the index cards, and their fonts, status stamps, the card width; in the outliner its background, rows, text, and font; in the inspector and its notes the strips, labels, synopsis card, and notes, and the Inspector Background, which is the same in every project; in focus mode its background, paper, and text. A color shows the shared palette and **The Theme's Color**; **Appearance Options...** opens this page of the options. Like the options, these menus change the look of the open project (the first line of the submenu says so), or, without a project, the look of new projects.

Click a color to change it, a font button to choose a font. The small picture at the top shows the result before you press **Apply** or **OK**. Your changes sit on top of the theme: a changed entry is shown in bold, the **↺** button next to it gives it back to the theme, and **Reset Colors and Fonts to the Theme** does so for all of them. A color you have not changed and the theme does not set follows the others; for example, the binder uses the color of lists until you give it one of its own. The **Inspector Background** colors only the inspector's lists and text fields; the fields on the toolbars, the ruler, and the lists of the options have the color of the window and the menus.

The font and size of the text you write are not part of the theme: they belong to the project (**Project > Project Settings > Formatting**, section 4).

**Themes of your own.** **Save as Theme…** in the options (or **View > Themes > Save Current Look as Theme…**) stores the theme together with your changes under a new name. It then appears in **View > Themes** like the others. **View > Themes > Manage Themes…** lists all themes: **Use This Theme**, **Duplicate…** (also for built-in themes, to get a starting point of your own), **Rename…** and **Delete** (your own themes only), **Export…** (writes a *.qbtheme* file you can pass on), and **Import…** (adds such a file).

When you choose another theme while you have changes of your own, {{APP}} asks whether to keep them with the new theme or to use the theme as it is.

Links in your text are stored with one blue; on dark paper they are shown in a lighter blue (**Main Editor > Links in the text**). Text you colored yourself keeps its color in every theme.

**Contrast of links.** Every built-in theme keeps its link colors (**Links in the text**, **Links in the interface**) at a contrast of at least 4.5 : 1 (WCAG 2.x) on every paper and background it shows them on (the editor's paper, the index cards, the synopsis, the notes, focus mode, and the lists and panels of the interface); a link color that would fall below is moved a little, toward darker or lighter, and each text area gets the link color that fits its own paper (a dark notes paper beside a light editor paper has its own, lighter link), so also on the standard olive paper (it was 4.05 : 1 before 0.99.0). A color you chose yourself is never changed: when your own colors fall below 4.5 : 1 (links, or the text on its paper), **File > Options > Appearance** shows a note under the list of changes that names the worst pair and its ratio. The note blocks nothing.

### Profiles

A theme is only a look: colors and fonts. A **profile** (since 0.95) keeps everything else of the program's settings: the language, all options, the toolbars and their places, the window's size and place, the panels shown, the dividers, the keyboard set and your shortcuts, the backups and the backup folder, the checks for updates, the standard colors, the saved layouts of **View > Layout**, and it names its theme, so switching the profile switches the look too. Your name and address, the name of this computer, the recent projects and the places of the welcome project are not part of a profile.

- **Switching.** **View > Profiles** lists the profiles; a click switches at once, without a restart (the language is the one thing that needs a restart; the program says so). The profile you leave is saved first. The toolbar **Profiles** (**View > Toolbars > Profiles**, off at first) shows the profile in use; a click on its button lists the profiles. A project's own settings (**Settings for: This project**) still come on top of the profile. The open project shows the look of the new profile, as when you choose a theme under **View > Themes**.
- **Default.** A program that has been used before takes its settings as the profile **Default** when it is updated to 0.95, so nothing is lost. A new installation starts with the program's standard settings, in the light or the dark theme as your system is set where the system tells. The first-start page fills in **Default**. **Default** cannot be deleted.
- **A new profile** from the settings as they are now: **View > Profiles > Save Settings as New Profile…** (or **Manage Profiles… > Save Settings as New Profile…**). The new profile becomes the one in use. **Manage Profiles…** also renames, copies and deletes profiles (the profile in use cannot be deleted; switch first).
- **Shelin's** is a profile that comes with the program. It stands at the top of the list, sets Sitka for new text and its own theme, and can be deleted; it then stays away after updates. Since 0.104.0 it has the toolbars as 0.103.1 arranged them (with the Labels and Status toolbars shown) and the places of the toolbars of the writer it was made for. A profile file saved before 0.104.0 still listed the toolbars as they were before 0.103.1; when such a profile is chosen, its toolbars get the same change once (Show Invisibles on Paragraph and Insert, Picture on Tools, no buttons of Speech Transcription and Translation Helper), and profiles saved from 0.104.0 on keep them as they are. Fonts it names that are not installed (Cinzel, Sitka) fall back to others. Its choice of the playback engine needs the add-on Extra Video and Audio Formats; the model choices of the writing tools apply only where those add-ons and models are installed.
- **Sizes on another screen.** The widths of the binder, the editor and the inspector are kept as shares of the window; a profile made on a large screen shows the same shares on a smaller screen or a tablet (the side columns keep a readable width), and the window is brought into the screen.
- **Export and import.** **Manage Profiles… > Export…** (or **File > Options > Manage > Export Profile…**) writes the profile to one file (*.qbprofile*) with its layouts and, if it is one of your own, its theme. **Import…** adds such a file as a new profile (it is not switched to). A file may name programs, folders, files or addresses; as with other files that come from someone else, you are asked before they are taken (a folder that does not exist on this computer would be no use). A profile that was not saved by this program on this computer (a file copied or synced into the profiles folder) asks about its programs, folders, files and addresses in the same way when you switch to it. An older file of options (*.qboptions*) can be imported as a profile too.

**Project > Save Project Settings to File…** stays as it was.

---

### Read Aloud

**Read Aloud** reads your text to you with a voice that runs on your computer. It is built into {{APP}} on every system and switched off until you set it up: nothing is downloaded and nothing is loaded before you do. The sound is only played, never saved to a file. Read Aloud needs only a voice model, which **File > Options > Read Aloud** downloads. The **AI Engine** that speaks is part of the program and plays the sound itself through the computer's sound system (ALSA, PulseAudio or PipeWire).

**The toolbar.** **View > Toolbars > Read Aloud** shows or hides the toolbar **Read Aloud**; it is shown from the start. It has **Play/Pause** (one button), **Stop**, a small **Voice** button with an arrow and, since 0.109.1, the **volume** button, which shows the volume in percent. A click on it drops down a slider from **0 %** to **200 %**: 100 % is the voice as it comes (each sentence leveled to the same loudness), above 100 % it is louder, and a limiter keeps loud passages from distorting. A change is heard at once, also in the middle of a sentence and while the reading is paused; the volume is kept for the next start. Its buttons follow **View > Toolbars > Toolbar Size**. **Play** reads the marked text; with nothing marked it reads from the cursor to the end of the text. The sentence being read is highlighted in the editor and the editor scrolls to it. Typing in the text stops the reading, because the places would no longer fit; a change of the format alone does not (since 0.106.2). **OK** in File > Options writes only the Read Aloud settings you changed there, and ends a running reading only when one of them changed (since 0.106.2). From **Play** to the end of the reading, the bottom line of the window says what the voice does (since 0.103.1): **Preparing Voice** until the first sound and whenever the voice waits for the next sentence (a model slower than real time pauses between sentences), **Playing Voice** while it plays, **Voice Paused** after **Pause**. **Every click on Play while no engine or no voice model is installed opens File > Options > Read Aloud**; with a voice installed, Play reads at once, also the very first time (since 0.106.2; before, the first click of all only opened the settings). The first Play after the program starts first loads the AI engine and looks for graphics cards in the background: for that moment the button is greyed out and its tool tip says "checking the AI engine"; the reading then starts by itself, and the window keeps answering.

**The Voice menu** (the small drop-down of the toolbar, since 0.100.0) lists the **voices** that are ticked on the settings page: one entry per voice with its style, such as "Female 2 · Calm", with the chosen one checked, and at the bottom **Read Aloud Settings...**. A choice sets the voice and everything the voice holds (style, speed, pitch, pauses, liveliness). The tool tip of the button shows the name of the voice chosen. An entry that cannot be used yet is greyed out, and its tool tip says why: a voice whose clip is not installed is greyed with "Voice not installed yet." until its pack comes, and a style that is not in the style pack is greyed with "This style is not in the style pack." The choices are kept for this computer. A setting of an earlier version (a voice, a style and a speed) becomes the built-in voice of the same voice and style.

**Which voice model reads (since 0.102.0).** Read Aloud has four voice models, from the best sounding to the fastest:

| Model | For | Languages | Download |
|---|---|---|---|
| **Qwen3-TTS 1.7B** (8-bit) | a graphics card of 8 GB | English, German | about 2.3 GB |
| **Qwen3-TTS 0.6B** (8-bit) | a graphics card of 4 GB | English, German | about 1.2 GB |
| **Pocket TTS** | every computer; it reads on the processor | English, German | about 260 MB a language |
| **Phonon** | very slow computers | English | about 66 MB |

With the **Engine** on **Automatic** the program takes the biggest one that your computer can run: Qwen3-TTS when a graphics card has room for it (or when the speed test found it fast enough without one), else Pocket TTS, and for English text Phonon when even Pocket TTS is slower than the speech it makes. On the page **File > Options > Read Aloud** the model form shows the model that fits, for you to download. You may choose another: the **Engine** menu has **Qwen3-TTS**, **Pocket TTS** and **Phonon**, and under Qwen3-TTS the **Size** menu has its two sizes. One short line under the menu says which engine reads and why. When the chosen model cannot be loaded as a reading starts (not enough free memory), another one that is installed takes over with **Automatic**, and the message line says so; with an engine chosen by hand the message line says why it could not load. Qwen3-TTS runs without a graphics card too, but on most computers slower than it speaks.

**The small voices.** Pocket TTS and Phonon read with six voices (Female 1 to 3, Male 1 to 3), which are real people's recordings that their makers gave free for such use, so they sound different from Qwen3-TTS' voices of the same name. They cannot do emotion and expression (the two sliders are hidden, and the styles Calm, Neutral and Action sound the same); speed, pitch, the pauses, the liveliness, the tick **Same reading every time** and the project's pronunciation list work as with Qwen3-TTS. The **Small Voices Engine**, a part of {{APP}}, reads them. Pocket TTS comes from the research lab Kyutai (Creative Commons Attribution 4.0), Phonon from Gradium (Apache License 2.0); both are downloaded from the model site Hugging Face and checked against the program's list. They take the place of **Kokoro** (0.100.0 to 0.101), which is gone: its files are listed on the page for you to remove.

**The voices of Qwen3-TTS.** Qwen3-TTS reads with six voices (Female 1 to 3, Male 1 to 3) in three styles each. They were designed for {{APP}} from written descriptions (for example "Female, young adult, warm clear mid-range voice") with a voice-design model; no voice is a real person's, and no recording of anyone was used. Each language has its own **voice pack**, a small download of about 20 MB per language (18 short reference clips with their words, and a note on how they were made). A **style pack** per language (25 short clips per voice, from calm to action) gives the styles; until it is installed, the three styles of the voice pack are used. **Installing a Qwen3-TTS model also downloads the voice pack of the Read Aloud language and then its style pack (about 66 MB), and choosing another language later downloads that language's packs** (when a Qwen3-TTS model is installed). Since 0.114.0 the program also fetches them whenever they are missing for the language in use: when you open the page **File > Options > Read Aloud**, choose another model, or press **Play**. The page and the bottom line say so. A download that did not work, or that you stopped, is tried again on the next of these occasions, or when you press **Measure**, not by itself. Only the voices of the one language are fetched. Each pack is checked against the program's list like every model file and unpacked into the program's data folder. The list of models shows a Qwen3-TTS model's size together with that pack. Until the pack of a language is installed, its voices stay greyed out with "Voice not installed yet." Deleting the last Qwen3-TTS model deletes the voice packs too. Models of earlier versions that this version no longer offers (Kokoro, the Pocket TTS of 0.99 and the 4-bit Qwen3-TTS) are no longer used; the page lists their files with their sizes so that you can remove them.

**The language Read Aloud starts with** is the language of the program, English or German (since 0.114.0; before, the number format of the computer decided it, so that Read Aloud could start in German under an English program). If you read before the update without ever choosing a language, yours stays as it was. You can choose the other language under **File > Options > Read Aloud**.

**File > Options > Read Aloud > Voice** (a top point of its own, with the page **Pronunciation** below it) has, from top to bottom: the **Language** (the program's languages; Bahasa Indonesia, Türkçe and Polski are greyed out, "no model for this language yet"); the short **model form** (the **Engine**, the **Size** where there is a choice, whether the model is downloaded and whether it fits this computer, and one button **Download** with its progress in the page itself; above it a line about the AI Engine, only when something is wrong with it); the **Device** (Automatic: the graphics card when the model fits its free memory, else the computer's memory and processor; a graphics card; or the processor; another choice counts from the next reading on, also when a model is loaded already: it is loaded again on the new device); the **model speed** (a short test sentence measures how fast the model speaks; since 0.103.1 the sentence is made twice and the second one is measured, because the first one after loading takes several times longer than the ones after it; the line says on which device it ran; when it is slower than real time the page says so, and Read Aloud then makes a few sentences ahead before it plays; **Measure** starts the test (since 0.114.0), **Cancel** ends it, pressing **Play** ends it too, and a test that takes too long ends by itself and counts as slower than real time; see *How fast the model speaks* below); one line that says what is still missing, or **Ready**; the list of **Voices**; the settings of the voice chosen (**Reading**); and a pointer to **General > AI Models** for the cores and the time a model stays loaded.

**How fast the model speaks (since 0.114.0).** The program measures the speed when you choose another model or device, when the voices of a model have come, when you press **Measure**, and by the way while Read Aloud reads: from the second sentence on, a reading gives the figure itself. When there is no figure yet, the line **Model speed** says why: the voices are missing, Read Aloud is reading or paused (press **Stop** first), or the last test failed, with its reason. A test that **Play** ended begins again when nothing is read any more and the page is open, and a test that runs is shown when you open the page again. With the **Engine** on **Automatic** the program chooses the engine by this figure, so one slow moment does not change it: a model that was fast enough so far counts as slower than real time only after two readings in a row were clearly slower (a test with **Measure** counts at once).

**The six voices' order and loudness (since 0.103.0).** With every voice model and in every language, **Female 1** and **Male 1** are the deepest voices and **Female 3** and **Male 3** the highest, and all of them are about equally loud: since 0.108.0 each sentence is measured while it is read and brought to the same loudness (-21 LUFS, by at most 6 dB either way), on every system. A voice you chose in an earlier version may therefore sound like another one of the six now: choose it again by its sound.

**Voices (presets).** The list **Voices** has every voice of the language in its three styles (Female 1 to 3 and Male 1 to 3, each Calm, Neutral or Action) as **built-in voices**, and your own. A **tick** in front of a voice decides whether it is in the toolbar's drop-down (from the start the six Neutral voices). A built-in voice cannot be changed or deleted; you can **Copy** it, switch its tick, and **Hide** it (**Show hidden voices** lists the hidden ones again; **Show** brings one back). **Add** keeps the voice and the sliders below the list as a new voice with the name in the **Name** field; **Save Changes** (your own voices only) keeps the changes in the voice chosen; **Remove** deletes one of your own. A voice belongs to the language of its voice and holds the voice, the two style steps, the sliders and the tick. The voices are kept for this computer, per language, and are not part of a project. These buttons act at once; the language and the voice chosen are kept with OK or Apply like the other settings. There is no way to add voices of your own recordings.

**Reading.** **Voice** (Female 1 to 3, Male 1 to 3); **Emotion** from whiny to happy and **Expression** from calm to active, five steps each, which choose among the 25 style clips of the voice (Calm is emotion 3, expression 1; Neutral 3 and 3; Action 3 and 5; a step beside these needs the style pack of the language, otherwise the page says "This style is not in the style pack."); the sliders **Speed**, **Pitch**, **Pause after a sentence**, **Pause after a paragraph**, **Pauses inside a sentence** (shorter or longer than the voice makes them) and **Liveliness** (five steps around the model's own, the middle one); and the tick **Same reading every time**, which fixes the seed so that the same text sounds the same.

**Voice settings and pauses (0.100.0).** The **liveliness** is the model's temperature (the middle step leaves the model's own). With **Same reading every time** the seed is fixed, so the same text sounds the same each time; without it each reading differs a little. **Speed** and **pitch** are applied after speaking. The **pause after a sentence** (250 ms from the start) and the **pause after a paragraph** (700 ms) are set on the sliders, and the pauses inside a sentence (at commas) can be made longer or shorter than the model made them; the scaling looks for the model's own gaps in the sound and leaves speech untouched. Read Aloud keeps a few sentences ahead and says in the message line when it is waiting for the next one (a slow computer).

**The pronunciation list of a project** (**File > Options > Read Aloud > Pronunciation**). A project can hold a list of **words with their respelling** (for example a name written as it should sound). Whole words only, upper and lower case alike, one list for all languages; it is applied to the text just before it is spoken, never to the text itself. A list holds at most 2,000 entries, a word of at most 100 characters and a respelling of at most 200 (more is dropped when the project is read). The list is part of the project, so it goes along with backups, encrypted projects and Live Sync; without an open project the page has nothing to edit. **Add...** and **Change...** open a dialog with the **Word**, **Spoken as** (the respelling), a short help text **per language** (long and short vowels, stress, how a sound is written in that language; choose the language under **Hints for**), and the button **Play**, which reads the respelling with the voice that is set. **Play is struck through while no Read Aloud model is installed;** a click on it then says where the model is downloaded. The toolbar's drop-down stays small: it has only the ticked voices.

**Memory and speed.** Read Aloud follows the same rule as the other AI functions (a model is unloaded after the minutes set in General > AI Models, and not loaded when it would bring the memory over 80 percent; the bottom line says so). A model is freed in the background, so the window keeps answering while a large model gives back its memory; a model that has to make room for another one is freed first, and the new one loads after that. It works at a low priority and makes only a few sentences ahead of the one playing, never a whole chapter.

### Handwriting

**Handwriting** lets you write with a pen or a finger and have the ink read into text. It is built into {{APP}} on every system. It needs a handwriting model, which **File > Options > Handwriting** downloads (the engine is part of the program); until there is one, the first use of the button opens that page. Russian has no model yet.

**The button.** The button is hidden at first: switch it on in **View > Toolbars > Handwriting Button** or in **File > Options > Handwriting**. Putting **Handwriting** on a toolbar of your own (**View > Toolbars > Customize Toolbars**) switches **Handwriting Button** on as well, and taking it off every toolbar switches it off (0.108.0). It sits on the Tools bar and has four looks: a greyed pen (off), a pen on a page (editor), a pen on the side pane (inspector) and a pen across both (both). **A tap** switches between off and the mode you used last; **a long press** (a right-click, or press and hold) opens the four choices: Off, Editor, Inspector, Both. The mode is kept for this device, not in the project.

**The three modes** share one writing area.
- **Inspector**: a new inspector tab, **Handwriting**, is a writing pad with a grid. The inspector opens when a mode needs it.
- **Editor**: a see-through layer lies over the editor's text; you write on the text, and the text stays visible under the ink. The inspector opens with the tab Handwriting, where the text you wrote is collected.
- **Both**: the layer lies over the editor, the line between the editor and the inspector, and the pad part of the inspector. The line cannot be dragged while this mode is on. The grid is only over the pad part.

**Writing and pointing.** With a pen, the pen writes; a short tap of the pen puts the text cursor there; the pen's side button selects text; fingers scroll (and a finger tap puts the cursor). Without a pen, one finger writes; a tap puts the cursor; a long press and a drag select; two fingers scroll. **Scratching words out** (a quick back-and-forth over them) deletes them: the ink that was not read yet, else the words of the text under the scratch, else a word of the strip. In the pad part a short tap is a dot of ink (the dot of an "i"), as it is beside ink you wrote just before.

**Reading the ink.** After the pause (a second at first) the line you wrote is read. Each ruled line of the grid is one line; without rows, ink that lies apart is read as lines. The ink stays for about 3 seconds and then fades over about 2 seconds; as it fades, the text read appears in the **strip** at the bottom of the inspector. Nothing goes into your text by itself.

**The strip.** A tap on a word shows its other readings; choose one to replace the word. Writing over a word with the pen or a finger corrects it. **Insert** puts the strip's text at the text cursor you set before (it moves with the text if the text changes) and moves the place behind it. **Pin** makes the text stick to the pen or finger: tap a text field (the editor, the notes, the synopsis) to show the place; the check mark on the pin drops the text there, the cross cancels it and the text goes back to the strip. **Clear** throws the text away.

**What is recognized.** A line of ink is read by a model that runs on your computer (PP-OCRv6 small, Apache License 2.0, 13 MB) with ONNX Runtime from the **Handwriting Engine**; nothing leaves the computer. It reads writing, print and handwriting, in English and German, with the letters of both. Each line is read alone: the ink of one ruled row of the grid is one line, and without rows the strokes whose middle lies near the box of the line so far belong to it. A **word list** of each language (the most frequent words with their frequency, made from wordfreq 3.1.1 by Robyn Speer, Creative Commons Attribution-ShareAlike 4.0; downloaded with the model, one per language) then corrects the words the characters gave: of the listed words that are close to what was read, the one that fits the shape of the ink and is common wins; a name or an invented word that no listed word fits better stays as it was read; a word that runs two words together is split when no single word fits. Each line is read with the main and with the fallback language, and the reading that fits better is kept. A tap on a word in the strip shows the next candidates and the raw reading. Without a word list for a language the characters are used as read.

**The model and the word lists.** **File > Options > Handwriting** has one line for them: what is still missing for your main and your fallback language, its size, and one button **Download**, which fetches all of it, one after the other, with the progress in the page. The **Handwriting Engine** (ONNX Runtime) is a part of {{APP}}; there is nothing to install. Removing the model and the word lists: in the list under **File > Options > General > AI Models**. The lines are read at a low priority on the cores set there, and the model is freed after the time set there.

**Hand protection.** While the pen writes, and for about one second after, finger touches in a zone around the writing (about 30 mm, wider on your writing hand's side and below) are ignored; large contacts are ignored while the pen is in use; without a pen, touches in a strip of about 15 mm at the edge of the screen are ignored. A short, small tap on a button or menu is always accepted.

**Options.** **File > Options > Handwriting** has: **Recognition** (the line with the download, the main language and a fallback language, English or German); **Writing** (the pause before a line is read, how long the ink stays, the fade, the ink color and width); **Grid** (ruled lines, writing lines with a baseline and a midline, squares, dots or none; color, line width, opacity; the size by a slider from small to large, with a sample beside it); **Hand protection** (on or off, left- or right-handed, strength); **Pen and finger**; and **Learning your hand**. Colors that you leave alone follow the theme.

**Learning your hand.** When you correct a line (another reading, or writing over a word), the picture of the ink and the corrected text are kept on this device, in the program's data folder, and never sent anywhere. You can switch this off and delete the kept lines on the same page; if a file cannot be deleted, a message names it. While an encrypted project is open, nothing is kept (the files would be plain); the page says so. Since 0.100.0 at most 3000 lines are kept: when a new one comes, the oldest is deleted.

**How it learns (since 0.105.0).** From your first correction {{APP}} notes the words you write and the letters it misread for others ("o" read where you wrote "a", for one). When it reads a word next time, a candidate that is one of your words, or that a mix-up of yours explains, can come first; the reading of the model stays among the candidates, and a word your corrections say nothing clear about stays as it was read. From about 150 corrected lines, {{APP}} also retrains the last layer of the recognizer for your hand: in the background, on the processor, never on battery or in energy-saving mode, and again after every 50 more lines. A tenth of the lines are kept back from the training; the new layer is used only if it reads those lines with fewer errors than the model's own, and it stays on this device (a file in the program's data folder, made for this model only). **Delete the kept lines** deletes the words, the mix-ups and the trained layer as well; switching learning off stops it all. How much the retraining gains depends on the hand; for one that the model reads well already it changes nothing.

## 17. Updates and add-ons

**Help > Troubleshooting and Development > Developer Guide: Updates and Add-ons** explains, for people who build {{APP}} or write add-ons, how updates and add-ons work and which tools make them; it also holds what a technically minded friend needs to set things up (media engines, compile format plugins, package, theme, layout and script format files, the files inside a project folder) and the environment variables the program reads.

{{APP}} is one program file (the AppImage). Everything the project makes for it is inside and works from the first start: the writing tools, the playback of audio and video, the importers, the themes and templates, the Translation Helper, and the engines of the AI functions. Nothing of it has to be downloaded or installed. Two things remain:

- **A new version** of {{APP}} is a new AppImage. The program looks for it, downloads it and puts it in the place of the old one when you say so (below).
- **Add-ons by others**: a color theme, a project template, a compile format, a dictionary or a writing tool that you or somebody else made. An add-on is one file ending in **.qbpkg**.

### Checking for updates

Since 0.92.0 {{APP}} can look for updates itself. It is the only thing for which the program contacts the internet on its own, and you can switch it off.

- **Help > Add-ons and Updates > Check for Updates at Startup** is the switch (on at first). **Help > Add-ons and Updates > Check for Updates Now** looks at once, whatever the switch says.
- **The first start** tells it on its page, before anything is contacted: a tick box *Look for updates when the program starts* (ticked) with the note that nothing about you is sent; one **OK** ends the page. A program that was started before 0.94.0 and has not seen the note shows it as a box with **OK** and **Turn Off**.
- **What happens**: a few seconds after the start, at most once a day, the program fetches one small file from the project's page (*shelin-boop.github.io/Quillbinder_Collection/updates-1.json*) and that file's signature. The request names the program ("{{APP}}") and nothing else: no version, no system, no language (since 0.100.0 its *Accept-Language* line says "*", any language, and not yours), no identifier, no cookie. As with every connection, the server (GitHub) sees your internet address and the time. The file lists the newest version of the program and of the project's add-ons; your program compares that with what is installed, on your computer. The file counts only when it carries the signature of the project's release key, and a file older than one already seen is ignored.
- **When there is an update**, a window names it: the program or the add-on, your version and the new one, what is new, and its kind. A **functional** update has three buttons: **Download and Install**, **Ignore This Version** (no more reminders for that version) and **Delay**. Delay waits longer each time: 1 day, 1 week, 2 weeks, 4 weeks; then there is one last reminder, and after it the reminders for that version end. A **recommended (security)** update has two buttons only, **Download and Install** and **Delay**: it cannot be ignored, and after the fourth delay it comes back every 4 weeks. When both kinds are there, one window lists them and follows the security rules. The window comes beside your work and does not take the keyboard.
- **Download and Install** fetches the files the list names, checks each against the size and checksum in the signed list and installs it (only files with the project's signature). Then it offers to start the program again.
- **When the new version needs a new AppImage** (other libraries than your AppImage has), {{APP}} downloads it, puts it in the place of the AppImage you started, wherever that is and under the same file name, keeps the one you had beside it as *…AppImage.before-update*, and starts again. Delete the kept file when the new version works for you. If the folder of your AppImage cannot be written, the new file goes into your Downloads folder and a message says what to do.
- **When the address cannot be reached**, the program tries twice, 5 seconds apart, and then shows a small text in the footer bar of the first editor, in the place of the save text, that fades in and out twice. No window, and at most once a day. (**Check for Updates Now** answers with a message instead.)
- **Switched off**, the program contacts nothing, as before 0.92.0. For computers that are set up for others, the environment variable `QB_NO_UPDATE_CHECK=1` keeps the automatic check from running whatever the switch says.
- An AppImage of a version before 0.92.0 that runs a newer program update cannot make secure connections; there the check says so when you ask for it, and stays quiet otherwise. Download the current AppImage once.
- What the program remembers about this (the switch, the time of the last look, what you ignored or delayed) is in *updates-state.json* in the program's data folder.

### Installing an add-on by somebody else

1. Choose **Help > Add-ons and Updates > Add-on Manager…**, press **Install From File…** and select the .qbpkg file, or double-click the file in your file manager.
2. {{APP}} shows what the package contains and who signed it. Click **Install**.
3. An add-on with program code is used after a restart; {{APP}} asks for it.

{{APP}} checks every package before installing it: damaged files, and packages made for a different version, are refused. A program update of the old kind (a .qbpkg file with the program in it, up to 0.106) is not taken any more: a new version is a new AppImage. The parts of a bundle are installed together: when one of them cannot be installed, none is (0.65).

**Signatures** (0.65). Every package on the project's release page is signed with the project's key, and {{APP}} carries the public half of that key. The install window says **Signed by the Quillbinder project** for such a package: it is the package the project published, unchanged.

- A package whose signature does not match (changed after it was signed, or damaged) is never installed.
- An **add-on** without it (one you or another person made) is installed only after a clear warning, with **Cancel** as the default. On the command line (`--install <file>`), a package without the project's signature is installed only when you add `--allow-unsigned`.

**Add-on keys** (0.91.3). Official add-ons, also those written by other authors, can be signed with a key of their own instead of the project's key. The project vouches for such a key with its own key, in a certificate that comes inside the package and allows the key to sign add-ons and nothing else. The install window then names the key: *Signed with the add-on key "Quillbinder official add-ons", which the Quillbinder project vouches for*.

- An add-on key that the project does not vouch for counts as no signature: the add-on is installed only after the warning.
- Add-ons signed with the project's own key, as all of them were up to 0.91.2, stay trusted. From 0.91.3 on, the project's own add-ons are signed with the add-on key too.

**The window that asks before an add-on is installed** (0.94.0) says first, in a sentence or two, what the add-on does. The technical lines (the libraries it brings, the speech or graphics engine, the runtime it was built for) are under **Details**, which is folded until you open it.

**The AI engines** (parts of the program). The AI functions run on your computer: speech recognition, reading aloud, handwriting recognition and, with the model Hy-MT3 7B, the Translation Helper. Their engines, the **AI Engine**, the **Handwriting Engine** and the **Small Voices Engine**, come with {{APP}} and are installed at the first start of a version; nothing of them is loaded until you use such a function. When one is missing or damaged, {{APP}} puts it back by itself, at the start or when you open the page of a function that needs it, from its own files and without a connection. The pages say something about an engine only then, or when it is switched off in the Add-on Manager. An engine that was put back while the old one was in use takes effect when {{APP}} is started again.

**The models** are separate downloads, because of their size (13 MB to several GB). {{APP}} contacts the internet for them only when you press a button, and asks no server what there is: the addresses are in its own list. (One exception, which you start by choosing a Qwen3-TTS model: Read Aloud then fetches the voices of its language, section 16.)

- **On the page of a function** (Speech, Read Aloud, Translation Helper, Handwriting) is one line with one button: the model that is chosen, whether it is there and fits this computer, and **Download** with the size. The progress is shown in the page itself; **Cancel** stops the download, and the next **Download** goes on from there. Where a function has a choice, short menus stand above the line: **Engine**, **Language** and **Size**.
- **The list of the models** is under **File > Options > General > AI Models**: every model of every function, the voices and styles of Read Aloud, the word lists of the handwriting, and the models and the dictionary of the Translation Helper, each with its **size on disk**, the **memory** it needs, **whether it fits this computer** (by the rule of the memory on the same page: *Fits*; *Fits later*, when other models or programs must first give room; *Does not fit*, when the model alone would bring the memory over 80 %: the text says the figures, for example "needs 5.8 GB; Quillbinder uses at most 80 % of the 6.8 GB of this computer (5.4 GB)"; a graphics card with room for the model counts), and its state. The languages and the license of the model that is marked stand below the list.
- **Download** fetches the marked model. Every file is checked against its size and checksum (SHA-256) before the model counts as downloaded. A download that stopped goes on where it stopped (a server that does not allow it sends the file again from the start). A model that needs more memory than your computer has is not offered. Where a license has to be accepted, a question comes first.
- **From Folder...** takes the files of a model from a folder, for a computer without a connection: download the model on another computer, copy its folder from *ai-models* in the program's data folder to a USB stick, and choose that folder here. The files are checked like a download and copied; a wrong file is refused.
- **Remove** deletes a downloaded model, or the part of one that a stopped download left (**Remove Partial Download**). The voices of Read Aloud can be removed, too; Read Aloud fetches them again when it needs them.
- **Transcription Model...** below the list chooses a model file of your own for Speech Transcription (section 10).
- **Files of removed models** appear below the list when older versions left models that the program no longer offers. **Remove These Files** deletes the ones that are ticked, after a question (the answer is No unless you say Yes): files you put there yourself cannot be downloaded again. A link in that folder is never followed.
- Which model of the Translation Helper translates and which one proofreads is chosen under File > Options > Translation Helper. A part that is switched off lists no models.
- Where a function lets you choose the device: **Automatic** takes the graphics card when the model fits into its free memory (as its driver reports it), else the computer's memory and the processor; or a graphics card you choose (NVIDIA, AMD and Intel cards through Vulkan); or the processor. The cores and the rule for the memory are those of **File > Options > General > AI Models**.
- Speech that is read aloud is only played, never saved as a file.

**Checking a download yourself.** Each release also holds *SHA256SUMS.txt* (the checksum of every file), its signature *SHA256SUMS.txt.sig*, and the public key *quillbinder-signing-public.pem*. In a terminal, in the folder with the downloads:

    openssl pkeyutl -verify -pubin -inkey quillbinder-signing-public.pem -rawin -in SHA256SUMS.txt -sigfile SHA256SUMS.txt.sig
    sha256sum -c --ignore-missing SHA256SUMS.txt

The first command answers *Signature Verified Successfully*, the second *OK* for every file you downloaded. To be sure the key file itself is the project's, compare its 32 bytes (`openssl pkey -pubin -in quillbinder-signing-public.pem -outform DER | tail -c 32 | od -An -tx1`) with the key in the program's source (*src/core/Signing.cpp*, and *packaging/quillbinder-signing-public.pem*): they begin with *bc 3c 58 00 08 3f 66 e6*.

### The Add-on Manager

**Help > Add-ons and Updates > Add-on Manager…** shows the parts of the program, and the add-ons by others when there are any.

- **Parts of the Program**: Paperback A5, Web Page Import, Word 97-2003 Import, Media Playback, Extra Video and Audio Formats, the Scriptwriting pack, Sticky Notes, Speech Transcription, Transcription Model, the Memoir template, Extra Themes, Name Generator, Scratch Pad, Text Statistics, Translation Helper, Story Arc Analyzer, **Live Sync over the Internet** (the network library of Live Sync between devices in different places, which is loaded only while you have switched that on), and the three engines: AI Engine, Handwriting Engine and Small Voices Engine. Each has a tick to switch it off (a part with program code: after a restart); a part cannot be removed. A new version of {{APP}} keeps what you switched off, and the settings.
- **Repair Parts** looks at the files of every part, the engines included, and installs again what is missing or damaged, from the program's own files. No connection is needed.
- **Add-ons by Others**: this list is there only when such an add-on is installed. Untick an add-on to switch it off without removing it; **Remove Add-on** deletes it. Themes, templates, and compile formats of an add-on appear in the usual places: **View > Themes**, the **New Project** window, and the **Compile** window.
- **Install From File…** installs an add-on by somebody else (see above).
- When a choice made here cannot be written (a full disk, a folder that cannot be written), a message says so with the file's name (0.92.0). Before, the window showed the choice as made and it was undone at the next start without a word. The same holds for an install: an add-on or a program version whose entry could not be written is reported as not installed, with what to do. When an install fails halfway and the version installed before cannot be put back, the message names the folder it is in and the name to give that folder.

### After a new version

A new AppImage brings its own program and its own parts. They are set up at its first start, in a small window that shows the progress; what you switched off stays off, and your settings, your projects and the add-ons by others stay as they are. An add-on with program code that was built for other libraries is not loaded any more; the Add-on Manager marks it, and its author has to build it anew.

Up to 0.106 a new version could also come as a small update file, which was kept in the program's data folder. Since 0.114.0 {{APP}} removes those old update files by itself: only program files, never anything of yours.

If the new file has another name or lies in another folder than the old one, choose **Help > Add to Application Menu** once, so that the menu entry and double-clicked projects use the new file.

### Removing Quillbinder

**Help > Uninstall...** (since 0.104.0) removes the program and everything it put on this computer: its settings and profiles, your own themes, layouts and templates, the add-ons and built-in parts, the AI models and engines, the dictionaries it downloaded, the handwriting data, Live Sync's data and its secrets in the key store (or the Quillbinder wallet), the caches and crash reports, the entry in the application menu, the file types it registered and the handler of the invitation links (since 0.105.0 on Linux too), and last the program file itself (the AppImage, with the copy an update left beside it). **Stays:** every project (also the welcome project and the working copies of Scrivener projects), the backups, the emergency copies of texts, the fonts you added with **Format > Font** (other programs may use them), and what the system keeps of its own (its list of recent files, its log, crash dumps). The window lists the places that stay. Since 0.109.0 it also names your own files that go: your **personal dictionary** (the words you added to the spelling check) and the **compile formats you made**; **Save a Copy...** copies them into a folder you choose. While this computer has encryption keys, the window says that they go too and that encrypted projects and backups cannot be opened without them: **Save Keys...** writes the folder "Quillbinder Keys" with your key into a folder you choose (a USB stick, for example), and **Uninstall** waits until the keys were saved or you tick that you have a copy or do not need them. **Uninstall** then closes the open project (it is saved; a project this device hosts with Live Sync is handed to another device when one is online, as when the last window closes), turns Live Sync off, removes everything, and ends the program at once.

---

## 18. The Markdown dialect

You do not need to know this to use {{APP}}; the editor shows formatted text. It matters only if you open the text files with another program. {{APP}} writes Markdown with these rules:

- **Every line is one paragraph**, as in a word processor. An empty line is an empty paragraph.
- Headings: `# ` to `###### ` at the start of the line.
- Block quote: `> `. Centered paragraph: `->text<-`. Any other paragraph style: `::Style Name:: text`.
- Character styles (from version 0.4): `<span class="Style Name">text</span>`. Only the names of styles are written into the text. What a style looks like is stored once, in the project file, so a changed style needs no change in the documents.
- Lists: `- ` and `1. `; two spaces per level of nesting.
- `**bold**`, `*italic*`, `~~strikethrough~~`, `==highlight==`, `<u>underline</u>`, `<sup>superscript</sup>`, `<sub>subscript</sub>`.
- Revision colors: `<rev1>…</rev1>` to `<rev5>…</rev5>`.
- Links: `[text](https://example.com)`; links to documents in the project: `[text](qb://ID)`.
- Images: `![](images/picture.png){width=300}` (the pictures are stored in the document's folder). A picture's description (0.62) is the text in the brackets: `![A brass lamp](images/lamp.png){width=300}`.
- Tables (0.62): a line `:::table` with the design in braces (JSON), one line per row with the cells between `|` (a cell's paragraphs separated by `<p/>`, a cell covered by a merged cell left empty, a `|` in the text written `\|`), and a line `:::` at the end.
- A picture beside the text or centered (0.62): `:::figure {"pos":1,"width":168}` (1 left, 2 right, 3 centered), the picture's line, the caption's lines, and `:::`.
- A line break inside a paragraph: `<br>`.
- Fonts set by hand (from version 0.3): `<span style="font-family:'DejaVu Sans'; font-size:14pt; color:#aa0000">text</span>`. The declarations are ordinary CSS, so other Markdown programs that allow HTML show them too. Possible entries: `font-family`, `font-size` (pt), `font-weight` (100 to 900), `color`, `letter-spacing` (em), `font-variant:small-caps`, `text-transform:uppercase`.
- Paragraph formatting set by hand (from version 0.3): a list in braces at the start of the line, before any other prefix: `{: align=right left=10mm right=5mm first=0mm before=6pt after=12pt line=1.5 tabs=20mm,50mmR} text`. `line` is a multiple (`1.5`), an exact height (`14pt`), or a minimum (`14pt+`). Tab stops end with `R` (right), `C` (centered), or `D` (decimal point); no letter means left. Only the entries you set are written.
- Script elements (from version 0.10) are paragraph styles named after the element: `::Script > Scene Heading:: INT. LIGHTHOUSE - NIGHT`. What an element looks like is stored once, in the project file, with the script format.
- A page break before a paragraph (from imported scripts and RTF files, from version 0.10): `{: page=before} text`.
- Versions before 0.62 show tables and figures as lines of text (`:::table` ...). If you go back to an older version, do not edit documents with tables or pictures beside the text.
- Version 0.2 shows both markers as plain text. If you go back to version 0.2, do not edit documents that contain them.
- Versions before 0.4 do not know your own styles: they show `<span class=…>` as plain text and treat paragraphs of your own styles as body text. If you go back to an older version, do not edit documents that use your own styles.
- Versions before 0.10 treat script elements as body text, and they remove the names of the elements from a script as soon as it has been shown in the editor and the project is saved. If you go back to an older version, do not open your scripts there (see section 20).
- A backslash makes the next character ordinary text: `\*` is a star, not italic.
- Notes follow the CriticMarkup convention:
  - `{>>inline annotation<<}`
  - `^[inline footnote]`
  - `{==text==}{>>linked comment<<}`
  - `{==text==}^[linked footnote]`
  - A comment may start with a color: `{>>@#ff8800 text<<}`.

**File > Convert Markdown ⇄ RTF File…** reads both this dialect and standard Markdown (where paragraphs are separated by empty lines), and when writing Markdown it asks which of the two you want.

---

## 19. Keyboard shortcuts

### Changing shortcuts

**File > Options > Keyboard** (or **Help > Keyboard Shortcuts**) lists every command, grouped by menu, with its shortcut and the standard shortcut the program came with. The styles of the open project and the layouts are listed as well, so a style or a layout can have a shortcut of its own.

1. Find the command: scroll, or type a part of its name or a shortcut such as "Ctrl+K" into the search field.
2. Click the command, click into the shortcut field below the list, and press the new keys.
3. If another command has that shortcut, you are asked whether to take it away from there. The other command then has no shortcut until you give it a new one.

**No Shortcut** removes the shortcut of the selected command, **Standard** gives it back the one it came with, and **All to Standard** undoes all your changes. Your changes are shown in bold. A shortcut needs Ctrl, Alt, or Meta, or must be a function key, because plain letters are needed for writing. **Export** and **Import** save your set of shortcuts as a file (*.qbkeys*) and load one, for example to carry it to another computer.

Shortcuts of styles belong to the name of the style: "Block Quote" has its shortcut in every project that has a style of that name.

### Shortcuts and the keyboard layout

A few of the standard shortcuts are keys that need **AltGr** on a German keyboard: **Ctrl+{**, **Ctrl+|** and **Ctrl+}** (align left, center, right), **Ctrl+[** and **Ctrl+]** (back and forward), **Ctrl+\\** (the list of script elements), and **Ctrl+=** (subscript). Since 0.94.0 the program looks at the keyboard layout of the system **at the very first start** (when no shortcut settings and no earlier start exist) and keeps the answer. With a **US layout**, or any layout other than German, the usual set above stays. With a **German (or Austrian) layout** these commands get keys that need no AltGr (the same set with a **French, Belgian, Spanish, Italian, Portuguese, Turkish or Dutch layout**, whose brackets and braces need AltGr as well; the Polish programmer's layout, whose AltGr letters ć and ń collide with Ctrl+Alt+C and Ctrl+Alt+N, moves only the four commands named below the table):

| Command | German set |
|---------|------------|
| Align left / center / right (also in the mind map) | Alt+Shift+L / Alt+Shift+E / Alt+Shift+R |
| Justify (mind map) | Alt+Shift+J |
| Back / forward | Alt+Shift+B / Alt+Shift+F |
| List of script elements | Ctrl+Shift+O |
| Subscript | Ctrl+Shift+D |
| Bring to front / send to back (mind map) | Ctrl+Shift+PageUp / Ctrl+Shift+PageDown |

The layouts that use AltGr for letters (Polish, Brazilian, and the others above) also move four commands off Ctrl+Alt+letter, which some systems read as AltGr: copy formatting Ctrl+Shift+Y, paste formatting Ctrl+Shift+U, go to document notes Ctrl+Shift+X, and (not on the Polish layout) show ruler Ctrl+Shift+W. Russian and Indonesian keyboards keep the usual set.

The menus show every key as the layout names it. A program that was used before 0.94.0 keeps its shortcuts as they were (nothing changes by itself), and so does every shortcut you set yourself under **File > Options > Keyboard**: a stored shortcut is never replaced. Since 0.95 the button **Use the Set of My Keyboard Layout…** at the bottom of **File > Options > Keyboard** applies the set that fits the keyboard layout in use now (for a German keyboard, the keys above). It first lists which standard shortcuts change; the shortcuts you set yourself stay. The set belongs to your profile. Where the system does not tell its layout, the usual set is used. (the keyboard settings of the desktop or the X server)

### The standard shortcuts

| Action | Shortcut |
|--------|----------|
| New project / open project | Ctrl+Shift+N / Ctrl+O |
| Save / close project / exit | Ctrl+S / Ctrl+W / Ctrl+Q |
| New document / new folder | Ctrl+N / Alt+Shift+N |
| Rename / duplicate | F2 / Ctrl+D |
| Move item up / down / out / in | Ctrl+Alt+Up / Down / Left / Right |
| Split at selection / with selection as title | Ctrl+K / Ctrl+Shift+K |
| Merge documents | Ctrl+Shift+M |
| Combined Text / corkboard / outliner | Ctrl+1 / Ctrl+2 / Ctrl+3 |
| Show or hide binder / inspector | Ctrl+Alt+B / Ctrl+Alt+I |
| Focus mode / full screen | F11 / Ctrl+Shift+F11 |
| Leave full screen | Esc (when nothing else takes it) |
| Focus binder / focus editor / other editor | Alt+1 / Alt+2 / F6 |
| Back / forward | Ctrl+[ / Ctrl+] (German layout: Alt+Shift+B / Alt+Shift+F) |
| Previous / next document | Alt+Shift+Up / Alt+Shift+Down |
| Reveal in binder | Ctrl+Shift+R |
| Find / replace / next / previous | Ctrl+F / Ctrl+H / F3 / Shift+F3 |
| Project search | Ctrl+Shift+F |
| Use selection for find | Ctrl+E |
| Find by formatting / next / previous | Ctrl+F3 / Ctrl+G / Ctrl+Shift+G |
| Scratch pad (add-on) | Alt+Shift+Return; from every program: see section 10 |
| Audio and video (add-on): play / pause | Ctrl+Return |
| Audio and video: skip back / skip forward | Ctrl+Alt+, / Ctrl+Alt+. |
| Audio and video: insert timestamp | Ctrl+Shift+Return |
| Filter corkboard or outliner | Ctrl+F (while one of them has the keyboard) |
| Link to document | Ctrl+L |
| Comment / footnote | Shift+F2 / Ctrl+Shift+F2 |
| Inline annotation / inline footnote | Ctrl+Shift+A / Ctrl+Alt+F |
| Take snapshot / with title | Ctrl+5 / Ctrl+Shift+5 |
| Project targets / project keywords | Ctrl+Shift+T / Ctrl+Alt+K |
| Import files / compile | Ctrl+Shift+I / Ctrl+Shift+E |
| Print current document | Ctrl+P |
| Fonts window / paragraph window | Ctrl+T / Ctrl+Alt+P |
| Font size bigger / smaller | Ctrl+> / Ctrl+< |
| Copy formatting / paste formatting | Ctrl+Alt+C / Ctrl+Alt+V |
| Paste with formatting / paste and match style | Ctrl+Alt+Shift+V / Ctrl+Shift+V |
| No Style / Heading 1 / Heading 2 / Heading 3 | Ctrl+Alt+0 / Ctrl+Alt+1 / Ctrl+Alt+2 / Ctrl+Alt+3 |
| The next six styles of the style list (Format > Style > Customize Style List) | Ctrl+Alt+4 ... Ctrl+Alt+9 |
| Go to the synopsis / go to the document notes (Navigate > Inspect) | Ctrl+Alt+Y / Ctrl+Alt+N |
| Small interface on or off (View > Small Interface) | Ctrl+Alt+S |
| Back up now | Ctrl+Shift+B |
| Script mode / list of script elements | Ctrl+8 / Ctrl+\\ (German layout: Ctrl+8 / Ctrl+Shift+O) |
| In a script: next element / change element | Enter / Tab (see section 4, Scriptwriting) |
| Zoom in / zoom out / reset zoom | Ctrl++ / Ctrl+- / Ctrl+0 |
| Zoom the area under the mouse | Ctrl+mouse wheel |
| Show or hide the ruler | Ctrl+Alt+R |
| Typewriter scrolling | Meta+Ctrl+T |
| Options | Ctrl+, |
| This manual | F1 |

---

## 20. Troubleshooting

### Crash reports and system information

If {{APP}} ends because of an error, it writes a **crash report** on your computer before it closes. If its window does not respond for 30 seconds (it hangs; the time is set under **File > Options > Extras > Crash Reports**), it writes a **freeze report** that shows where it is stuck; if it recovers, the report says after how long. Nothing is sent anywhere. The next time you start {{APP}} after a crash, or after you had to end a frozen {{APP}}, a message tells you what happened. If it ended within a minute of starting, the message offers **Start Without the Last Project**, in case the project is the cause.

- **Help > Troubleshooting and Development > Crash Reports…** lists the crash and freeze reports with their date and kind of error ("freeze (recovered)" when {{APP}} went on working). **Copy to Clipboard** copies the selected one, so you can paste it into a message to whoever looks after {{APP}} for you; **Open Folder** shows the files; **Delete** and **Delete All…** remove them. The newest 20 reports are kept (**File > Options > Extras > Crash Reports** changes the number).
- **File > Options > General > Warnings > Show Internal Log Console** shows the messages of the program and of Qt since it was started (the last 1000), with new ones as they come; useful when something does not work and no message says why.
- **Help > Troubleshooting and Development > System Information** shows the same snapshot of the program and the computer that a report carries. It starts with **Things to look at**: what may cause trouble soon, such as a nearly full or read-only drive, a project on a network folder, a backup drive with less free space than the project needs, little free memory, a long automatic-save time, automatic backups switched off, or recent crash and freeze reports. Then come the program version, the runtime (the set of libraries inside the AppImage, with the release day of its Qt and how old it is: an old runtime means a newer AppImage may bring security fixes) and installed updates and add-ons, the operating system, desktop, screens (since 0.93.1 with the area a window can use on each), the input devices (keyboard, mouse, touch screen, pen) and whether the on-screen keyboard is shown (0.93.1), processor and memory, the folders with their free space, the settings for saving and backups, and the open project. Use **Copy to Clipboard** or **Save As…** when you report a problem that is not a crash.

A report names files, folders and documents, and the commands and keys used shortly before the error (typed letters are only counted, never recorded). It holds no text of your documents. Your home folder is written as **~**.

If {{APP}} was stopped from outside or the computer was switched off without closing it, there is no report, but the next start tells you as well. In both cases your work is saved up to the last automatic save, a few seconds before the end; look at the document's snapshots or the newest backup if something is missing (sections 11 and 15).

**"The project file cannot be read."** If the project file (*YourTitle*{{FILE}}) is damaged, for example by a crash of the computer while it was saved, {{APP}} offers the copy it keeps of it (from the last time the project opened): **Use the Copy**. The damaged file is kept beside it (*… .damaged-<date>*). Changes to the binder since then (titles, order, labels) are missing; the texts are all there, and documents made since then are put into the folder **Recovered Documents** in Research, named by their first line.

**"The project file contained characters that are not allowed in it."** Versions before 0.20 could save invisible control characters (pasted from other programs into a title or a synopsis), after which the project no longer opened. {{APP}} removes them when it opens the project and tells you; nothing else is changed. Since 0.20 they are never saved.

**A document is shown empty, with the note "The file of this document cannot be read".** Its text file is there but cannot be read (its permissions were changed, or the drive it is on went away). {{APP}} shows it empty and does not let you edit it, so that the file is never overwritten. Check the file's permissions or the drive, then close and open the project again.

**Pressing Page Down or Page Up closed the program.** This was an error in versions before 0.19; update to 0.19 or later. Until then, scroll with the mouse or the scroll bar.

**The program does not start when I double-click it.** Right-click the file > Properties > Permissions and tick "Is executable" (in Dolphin: "Allow executing file as program"). Then double-click it again.

**The file dialogs look different from other KDE programs.** Switch **Use the desktop's file dialogs** on under **File > Options > General** and restart {{APP}}.

**Toolbar icons are hard to see in a dark or light theme.** {{APP}} picks the light or dark set of your desktop's icons to fit the theme. If the desktop has no fitting set, it uses its own icons. If single icons still do not fit, choose **Default (Follow the Desktop)** under **View > Themes** and set the colors in the desktop's own settings.

**I changed colors and want the theme's back.** **File > Options > Appearance > Reset Colors and Fonts to the Theme**, or the **↺** button next to a single color or font.

**A program update did not start.** {{APP}} switches a failing update off by itself (section 17). You can try installing it again, or keep using the built-in version.

**A compile format is missing.** Look at **Help > Troubleshooting and Development > System Information**: under *Compile formats* it says which program the format needs. Install it in Discover and restart {{APP}}.

**The spelling check does not know my language.** {{APP}} checks English and German (since 0.108.0 only these two). The dictionaries come from your system: for German install the package *hunspell-de-de* (or *hunspell-de-at*, *hunspell-de-ch*) in Discover, for British English *hunspell-en-gb*.

**The project "seems to be open in another window or on another computer."** This happens when the project is in a synced folder that is open elsewhere, or after a crash on another computer. If you are sure it is not open anywhere else, choose **Yes**.

**Alt+drag does not open a copyholder.** Some desktops use Alt+drag for something of their own, such as moving windows. Use **Navigate > Open > In Copyholder** or the right-click menu of the document instead, or change the key in the desktop's window settings.

**After going back to an older program version, a script is plain text without its layout.** Versions before 0.10 do not know script elements and save a script they have shown as ordinary text. Start the current version again. The text is all there; to get the layout back, restore the document from a snapshot or a backup made before (sections 11 and 15), or give the paragraphs their elements again with the pop-up menu in the footer.

**The scratch pad shortcut does nothing in other programs.** Shortcuts set in **File > Options > Keyboard** work only inside {{APP}}. For other programs, the desktop must start the command (section 10, *From every program*). If you move the AppImage, enter the command again (it names the AppImage's place).

**The scratch pad's camera says it cannot read the screen.** Under Wayland only the desktop's own screenshot program may do that. Install *Spectacle* (`sudo apt install kde-spectacle`) and try again.

**Edit > Writing Tools says "No writing tools installed".** The tools are parts of the program that can be switched off: set their ticks in **Help > Add-ons and Updates > Add-on Manager**, and press **Repair Parts** there when one is missing.

**An audio or video file only offers "Open with Default Application".** The part *Media Playback* is switched off: set its tick in **Help > Add-ons and Updates > Add-on Manager**. The line below the button says what is missing.

**A video plays but there is no sound, or an audio file says "No sound output was found".** {{APP}} plays sound through the desktop's sound server (PipeWire or PulseAudio). Check that sound works in other programs and that the right output is chosen in the desktop's audio settings; {{APP}} follows a change of the output at once.

**"This file cannot be played here: it uses H.264 and AAC ..."** The file is in a format licensed under patents, which *Media Playback* leaves out. The part **Extra Video and Audio Formats**, which plays them, is switched off: set its tick in **Help > Add-ons and Updates > Add-on Manager** (or press **Repair Parts** there when it is missing), and restart {{APP}}.

**A file does not play, or plays without picture.** Some kinds are not part of the built-in decoding (AV1 video, WMA Pro, WMV 9). Open the file with another program (right-click the player: **Open with Default Application**), or convert it into another format.

**A .doc file is added as a file, not as text.** The part **Word 97-2003 Import** is switched off (**Help > Add-ons and Updates > Add-on Manager**); set its tick and restart {{APP}}. A message after the import names what it left out. Word 6.0 and 95 files need LibreOffice (`sudo apt install libreoffice-writer`).

**A web page comes in empty or with the wrong part.** Untick **Only the article** in the Web Page window to take the whole page and delete what you do not need. Pages that need a login or are built entirely by scripts cannot be read without a browser: open the page in your browser, select the text, and drag it into the binder (it becomes a new document). "Secure web pages cannot be fetched" means OpenSSL 3 is missing (`sudo apt install libssl3`, part of every Ubuntu) or the add-on is damaged (install it again).

**The first second of a file is silent or the time stands still at first.** The sound output needs a moment to start; with some sound servers more than a second. Rewind a little (Ctrl+Alt+,) if you missed the start.

**The pages in page view do not match my printed manuscript.** They are not meant to: page view shows your text on sheets while you write. The paper can be the same (**File > Paper Size and Margins**, **Same paper for all three**), but the fonts, titles, and margins of the finished file come from the compile format (section 13).

**"Scrivener has this project open."** Scrivener leaves a lock file in the *.scriv* while it has the project open, and after a crash. Close the project in Scrivener (on every computer) and open it again here; if Scrivener is not running anywhere, choose **Yes**.

**A project in Scrivener format does not show my latest changes from Scrivener.** {{APP}} reads the *.scriv* again only when the project is opened. Close it here (**File > Close Project**), let Scrivener or the sync service finish, and open it again.

**The menus Insert, Navigate, Project, Documents, and Format are gray.** No project is open. Open or create one (File menu).

**Where to report a problem.** **Help > Report a Problem** opens the project's issue page (https://github.com/Shelin-boop/Quillbinder_Collection/issues/new/choose) in your browser, with a form for a problem and one for a wish; you need a GitHub account, and you can write in English or German. Issues are public: do not attach your manuscript or your project; **Help > Troubleshooting and Development > System Information** (**Copy to Clipboard**) holds what a report needs about the program and the computer. A **security problem** is not reported there but privately, as described in *SECURITY.md* of the project (the repository's Security tab, **Report a vulnerability**).

**The table of contents of a Word file has no page numbers.** The page numbers are filled in by the word processor when it updates the field; update it there.

**Something went wrong with a document.** Look in the inspector's snapshot tab, or restore a backup (section 15).

## 21. Live Sync

**What it is.** Live Sync (0.99.0) keeps one project the same on several of your own devices in the same network (for example a desktop and a laptop, or a tablet), and several people can work in one project at the same time. The devices do not have to be connected all the time: since 0.111.0 you can write on every one of them at any time, and they are brought together when they meet again (see **Writing without a connection** below). It is **off until you turn it on**: with it off nothing runs, nothing listens on the network, and the program shows no button, tab or mark of it. It works over your own network (Wi-Fi or cable) without a server or an account, and, when you turn that on as well, over the internet through a small sync server (see **Over the internet** below). If you own a NAS that runs all day, it can keep the projects and make their backups, so that no other device has to be on (since 0.111.0; see **A server on your NAS** at the end of this section).

**Where to start.** Turn on Live Sync on both devices (the next paragraph). Then it depends on where they are:

- **In the same network** (at home): pair the two devices once (**Pair a Device...**, below), share the project on one of them, give the other access, and join it there.
- **In different networks** (over the internet): no pairing is needed. Turn on sync over the internet on both, share the project on one device, choose **Invite over the Internet...** there, and **Join a Project...** on the other one (see **Inviting a device** below).

The commands are in the menu of the **Live Sync** button, at the bottom of the binder.

**Turning it on: File > Options > Live Sync.** The page has **Turn on Live Sync**, **This device's name** (the name your other devices see), **Keep hosting when the last window is closed** (off at first: with it off, closing the last window of a project that others are working on asks first and then ends the hosting, and after about 30 seconds a connected device that may host takes over, as it does when this computer crashes or loses its connection; with it on, the hosting goes on in a small background program of {{APP}} that shows a window "Hosting n projects for other devices" with **Open Project** and **Stop Hosting and Quit**, and the next start of {{APP}} takes the hosting back; if that background program does not start, {{APP}} tells you when it closes), and **Paired Devices** with **Pair a Device...** and **Remove**. Two folded parts follow: **More Ways to Connect** (this device's addresses and port, and **Connect by Address...** for a network that does not announce devices) and **Details** (a short fingerprint, the protocol and the round-trip times; never any content). A line on this page says where this device keeps its keys: in the system's key store (KWallet or the Secret Service), under a **Quillbinder PIN**, if you chose that, or, where the system has no key store, in the Quillbinder wallet. The switches take effect at once; there is nothing to confirm with OK.

**When it starts (since 0.103.0).** Live Sync stays on from one start of {{APP}} to the next, but it starts only when it is needed: when you open a shared project, or use one of its commands (**Share This Project...**, **Join a Project...** and the others), or press **Start Now** on its page. So {{APP}} asks for no password at its start. One exception (since 0.112.0): a device that knows a **server with locks** for encrypted projects (see **Encrypted projects** below) starts Live Sync shortly after the program, because the server may need it; if this device keeps its keys behind a password or a PIN, {{APP}} asks for it then. Until Live Sync has started, your other devices cannot reach this one; the tip of the **Live Sync** button says so.

**The Quillbinder PIN (since 0.103.0).** The first time {{APP}} keeps a password or a key on this device, it asks where: in **the system's key store** (it can open with your login, so you type nothing extra; if it is locked, your system asks for its password in its own window) or under **a Quillbinder PIN** (it works without your system's key store; if you forget it, you have to set up your saved secrets again). **File > Options > Encryption** has the choice, for a device that keeps something already as well: what is kept is moved at once, and when that does not work, nothing is changed. A PIN has at least eight characters with at least one letter, and an easy one is refused. {{APP}} asks for it once after each start, when a saved password or key is first needed. The passwords and keys are then in one encrypted file in the program's data folder (Argon2id, AES-256), and the PIN is saved nowhere. **Change PIN...** is on the page; **Forgot PIN...** is in the window that asks for it: it puts that file aside and starts again without it, so this device gets a new key: each of your encrypted projects has to let it in again (**Join a Project...**, or the six words of the recovery sheet), and your other devices have to be paired with this one again. Your projects are not changed. The file is only as safe as your user account, your disk and your backups: a copy of it, for example in a backup of your home folder or on a stolen disk without disk encryption, can be tried with every PIN on another computer. The system's key store is the safer place; with the PIN, keep the data folder out of backups that leave this computer.

**The Quillbinder wallet.** A computer without a key store keeps its keys in a wallet of its own: one file in the program's data folder, locked with a master passphrase. The first time a key has to be kept, a window asks you to choose the passphrase and to type it twice; a weak one is refused, with the reason (twelve characters at least, and not guessable). After that the passphrase is asked once each time you start the program, when a key is needed. It is stored nowhere. If you lose it, the keys in the wallet are lost: Live Sync's device key is then made anew and the devices have to be paired again, and each of your encrypted projects has to let this device in again (**Join a Project...**, or the six words of the recovery sheet).

**Pairing.** Devices trust each other only after you paired them. Open **Pair a Device...** on both devices, in the same network. While the window is open the device can be found (for up to ten minutes; **Stop Being Found** ends it, **Let This Device Be Found** starts it again), and each device shows in the other's list. Choose the other one in the list on one of them. When nothing is found after a few seconds, the window says what to check and shows this device's address, to type on the other device under **Connect by Address...** (some routers, and guest networks, keep their devices apart). Both devices now show the other's name (the name chosen on its Live Sync page) and the same six digits in large type. Compare them, and press **Codes Match** on both devices only if the other device shows these same six digits now, or **They Differ** if they are not the same: then someone else may be between the devices, and nothing is paired. When a pairing stops, the window says why in a sentence (for example that the other device's window is closed or busy); if the other device did not take part as it should, the window warns that someone on the network may be listening in, and nothing is paired. Closing the window pairs nothing. On the network a device announces itself under an id that changes every hour and that only the devices paired with it can recognize; Live Sync of 0.100.0 does not work with Live Sync of 0.99.x: both devices need 0.100.0 or newer, and a device that you paired with 0.99.x is not used any more: the Live Sync page marks it "pair again", and you pair the two again after the update. A device of another version is refused at once with a message that tells you to update both devices. Since 0.111.0 all devices of a shared project need 0.111.0 or newer: one with 0.110 is refused, keeps what it has, and takes part again after its update. Two devices whose clocks differ by up to 12 hours still find each other. Every pairing has keys of its own: each paired device gets its own hourly name from this device, and a connection shows the device's long-lived key only inside the encrypted channel and only to a device that proves it is paired (or while your pairing window is open). Someone on the network who is not paired sees a different throwaway certificate every time and learns nothing that identifies the device. **Remove** (on the Live Sync page) takes a device away at once: it loses its access to every project of this device, it can no longer recognize this device's hourly names (the other paired devices are not affected and need nothing done), and it has to be paired again. The other device may still list this one then; that does not matter: pair the two again from either of them (before 0.111.0 this could fail while only one of the two had removed the other).

**Sharing and joining.** Open the project and choose **Share This Project...** in the menu of the **Live Sync** button (at the bottom of the binder; the button shows only while Live Sync is on). This device is then the **host** of the project: its folder is the project. If other devices are paired, the window **Hosted Projects** opens by itself (later: **Hosted Projects...** in the same menu); there you give each paired device access: **Editor**, **Reader** (may only read) or **None**. **Invite...** in that window lets in a device that is not paired yet (since 0.103.0): **In This Network, as Editor...** or **as Reader...** opens the pairing window, and the device you pair there has its access at once; **Over the Internet...** opens the invitation described below. A change takes effect at once: a device set to **Reader** loses its edit locks and goes on read-only, and a device set to **None**, or taken away with **Remove**, is disconnected, can no longer join, and is no longer in the project's list of devices; a line above its text says so (since 0.113.0), and its copy stays there to read. On the other device choose **Join a Project...**: it lists the projects of the paired devices that are on; a device that is not paired yet shows as "Pair first". A paired device that is on and has given this one no access yet shows as **Ask to Join** (since 0.103.0), with its name only. Choose it and press **Ask to Join**: that device asks its writer, "... asks to join a project that you share", who picks the project and **Allow as Editor**, **Allow as Reader** or **Refuse**. The question waits five minutes; **Stop Asking** takes it back. A device whose question was refused cannot ask again for half a minute. Both devices need 0.103.0 or newer for it. Joining makes a full copy on that device (a progress bar shows it) and opens it; the window waits for the whole copy however long it takes, a large project over the internet too (since 0.106.2; before, it gave up after a minute while the copy went on), and gives up only when the copy never starts or the host cannot be reached for five minutes; the copy is kept in the program's data folder, not where you keep your own projects. Each copy gets a folder of its own there; a folder that holds an earlier copy (one you left, which stays as a project of its own) is never used again for a new one. A project in Scrivener's format cannot be shared, and the command is off for it: save it as a {{APP}} project first (**File > Save As...**). While a project is shared, it cannot be encrypted or decrypted, and since 0.112.0 the program refuses it and says so: choose **Stop Sharing** first, change the encryption, and share the project again. Changing between Markdown and RTF is best done before you share, too.

**When Live Sync was set up anew.** A project's folder keeps who shares it. After you have set up Live Sync or the whole program anew, this device is a new one for Live Sync, and the folder still names the earlier one. **Share This Project...** and **Put on the Server...** then ask first (since 0.114.0; before, they refused): the window **This Project Was Shared Before** names the device and the day of the last sharing. If nobody shares the project from this folder any more, press **It Is Not Shared Any More**. What Live Sync kept for the earlier sharing is put aside in the project's folder, in *livesync-local/earlier*, and the project is shared anew; no text is changed or deleted. Your other devices join it once more. If another device really does share it from the same folder (a cloud or network folder), press **Cancel** and join the project instead.

**Joining an encrypted project (since 0.113.0).** A project with a key of its own (section 15) shows a device that is new to it only its title, until one of the devices that have access lets it in. After **Join a Project...** the new device says that it waits, and the question comes up on your devices that are on: "... wants to open the encrypted project ...". Say whether it is one of your own devices or somebody else's, and press **Allow**. The new device then gets the key of this one project by itself; no other project opens with it. When the two devices have never been paired with each other, for example because both know only the server, they both show six digits first: compare them, and press **Codes Match** on both only if they are the same. A question that you close goes on waiting under **Access to Projects...** in the menu of the **Live Sync** button. If none of your devices is on, choose **Type the Six Words...** on the new one and type the words of the project's recovery sheet. **File > Options > Encryption > Devices...** shows who has access, and takes it away again. A project from before 0.113 needs your one key on the new device instead (**Import Keys...**), until you change it over.

**The button.** It is at the bottom of the binder, beside the status icons; with the binder hidden, both are at the bottom left of the editor. In a narrow binder it shows its icon without the word. The word has a fixed place, so the icons behind it do not move when it changes; a word that is too long for the binder ends in "...", and the tool tip shows it whole. Its icon has a shape and a color, and its text says the state: **Not shared**, **Everything sent** (what you wrote on this device is on another device, too: you can switch it off or take it with you; since 0.111.0), **Up to date** (nothing is waiting, but no other device is there now), **Sending changes...**, **Not connected** (no other device can be reached; you can go on writing), **Problem** (the tip says what). With no shared project open it shows the worst state of all your shared projects. The menu: **Share This Project...**, **Join a Project...**, **Request Backup**, **Transfer Hosting...**, **Hosted Projects...**, **Put on the Server...**, **Changed on Two Devices...** (since 0.111.0), **Recovery Drafts...**, **Fonts of This Project...** and **Stop Sharing** (on a joined project **Leave**); a command is on only where it can act. **Stop Sharing** on the host ends the sharing for every device that is connected at that moment: each one says so, keeps its copy as a project of its own, and none of them takes over hosting. A device that is not connected then is not told; choose **Leave** there. The windows that have the project open are not left in the shared state: each opens it again at once as a project of its own, and you can type in it right away. The project can be shared again at any time, which starts a new sharing.

**Who edits what.** A document is edited on one device at a time. The first key you type, or a paste, takes the document's lock; the others see it read-only. In the binder a document that another device edits has a padlock ("Being edited on ..."), a document you edit yourself a small pen, and a document whose holder cannot be reached a dimmed padlock ("Not reachable since ..."). Moves and other changes of the structure, the project's settings, an object or a mind map are locked the same way, but only while they are being made. A document that you delete or put into the Trash while it is being written in on another device, or was changed there just now, stays where it was, and a note says so (since 0.111.0). Since 0.105.0 a document's lock is a **write token**: it is free again 5 seconds after your last change (Co-Op, below), and the next one to type takes it.

**Writing without a connection (since 0.111.0).** Every device that may write can always write, also when it reaches no other device: a tablet on the train, a laptop in a café, or a PC while the NAS is off. After about three seconds without a connection (up to 15 when the other device falls asleep or its network is gone without a word) the bar over the text says "Not connected. You can go on writing ...", with the device that was active last and when ("Last active device: Tablet, seen on 2026-12-26 at 14:05."). Everything works as usual there: new documents, moving, snapshots, the settings, and the hourly backup. You can also close the project and open it again. When the devices reach each other again, they are brought together by themselves, usually within seconds, and you can go on writing meanwhile:

- **What was changed on one device only** goes to the others. This holds for each part by itself: a new title on one device and new text on the other are both kept.
- **What was changed on two devices** is never mixed and never chosen for you. Both versions are kept, and you are asked (the next paragraph).
- **A document deleted on one device and changed on another** stays in the project. A document that one device put into the Trash and another one changed is in the Trash, with the changes. A document that was moved on two devices is where the other device put it. A bar tells you of these cases once.

Which version is newer is decided by a mark that every change carries, and not by the clock: a device with a wrong date does no harm. A device with read-only access sees the project as it was when it was connected last. After the update from 0.110, a device has to reach the host once before it can write alone; until then the bar says that the project can only be read there. **Before you switch a device off or take it away, look at the button: "Everything sent" means that nothing is on this device alone.** Text on a device that is lost or broken before it met another one is gone.

**Changed on two devices (since 0.111.0).** When the same text, notes, title, or other part was changed on two devices while they were not connected, one version is in the project, and the other one is kept beside it until you decide. Nothing presses: you can go on writing and decide later, on any device. A bar over the text says "'...' was changed on two devices.", names both devices with the time of their last change, and offers **Compare**, **My Version**, **Other Version**, and **Keep Both**. Such a document has a mark in the binder. When it is not the open one, a bar says how many are waiting; **Decide...** there, or **Changed on Two Devices...** in the menu of the **Live Sync** button, opens the window that lists all of them, shows what differs, and has the same buttons.

- **My Version** and **Other Version** choose the one that stays. The version of a text or of notes that you did not choose becomes a snapshot of the document; anything else goes to the Trash, so nothing is lost.
- **Keep Both** leaves the version in the project as it is and makes a document of its own of the other one, beside it.
- **Take Over Single Changes...** opens the compare window with both versions of a text: choose change by change what goes into the project. The question stays until you answer it.

An answer goes to all devices, and the question is gone everywhere. If somebody is writing in the document, or changed it in the meantime, the window says so; look at both versions and answer again.

**Co-Op: writing together, live (since 0.105.0).** Everyone who has a shared document open sees it being written: what the holder of the token types reaches the others within about half a second (over the internet, as fast as the connection allows), with a blinking mark in the writer's color and the writer's name on a small see-through plate above it (the plate goes 2 seconds after the writer's last key or move, so that it does not cover the line above, and comes back with the next; since 0.106.2), and the text just written stays tinted in that color for 5 seconds before it fades. The others watch; their copy is read-only while the token is held. 5 seconds after the writer's last change the writer's text is saved, the token is free, and whoever types first takes it; nothing typed is lost at the handover, because the token moves only after the last change has arrived everywhere. **Follow the Writer** in the menu of the Live Sync button (on at first) keeps the writer's place in sight while you watch; switch it off to read elsewhere in the document. Each device has its own color: **Your color in Co-Op** on the Live Sync page of File > Options (**Standard** gives the device a color of its own from twelve; the button shows that color once Live Sync has started on the device, and says **Set when Live Sync starts** before that, since 0.106.2). The host of the project makes sure that no two devices of a shared project look alike (since 0.106.2): a device keeps the color chosen in the options while no other device has one like it, and otherwise gets a free one, the same on every screen. Co-Op needs 0.105.0 or newer on the writer's device, the host and the watcher's device; a device with an older version still gets the changes when they are saved, as before. Co-Op is always on: there is no mode to choose.

**Asking to edit.** On a document held elsewhere a bar says "Read-only: being edited on ..." with **Ask to Edit**. While you wait for the answer, the bar says "Asked ... to let you edit '...'..." and offers **Cancel** (since 0.109.3; before, it offered **Take Over** for a moment right after asking, which then did nothing). The other device sees "... asks to edit '...'" with **Save and Hand Over** (it saves, lets go, and you can type) and **Decline**. A decline tells you "'...' is being worked on on ..." and restarts the waiting time of 20 seconds; you may cancel, or ask again. When the time has run out without a yes (also when the other device cannot be reached), the bar offers **Take Over**: a snapshot of the document's last saved text is made first, and what the other device wrote and has not sent is kept: when you wrote nothing in the document meanwhile, it goes into the project, otherwise you are asked which version stays (see **Changed on two devices** above). What is typed there after that is not taken in, and a note says that the document is edited on another device now; it is free again once you have written nothing for 5 seconds. The **Live Sync** tab of the inspector shows the same for the selected document (**Ask to Edit**, **Take Over**, **Stop Editing**), and who takes part and what each one edits, the last backup, what is waiting for your decision, and the number of recovery drafts.

**Fonts of the project** (0.111.0). A device that does not have a font of the project shows the text in another one, with other lines and pages. So {{APP}} can send the fonts along. When you open a shared project whose fonts are on this device and not yet in the project, a bar above the editor names them with their size and asks once for this project: **Send** or **Do Not Send**. **The fonts then go to all devices and people of the project, and you are responsible for being allowed to use them there: the license of each font says what is allowed.** After **Send**, a font you begin to use later goes along without a question; the devices that have a font send it, whoever wrote the text.

- **What is sent:** the fonts that the project's texts, notes, styles, comments, objects, and mind maps really use, with all their typefaces, up to 64 MiB a file. They are files in the project's folder *fonts*, and an encrypted project encrypts them too. In the backup folder they lie once beside the backups (section 15).
- **What is not sent:** a font that says itself that its license does not allow passing it on, a font without a usable file (old bitmap and Type 1 fonts), and the fonts of a device that answered **Do Not Send**. Install such a font on the other device by hand.
- **On the other devices** the fonts are known to {{APP}} only, while it runs; nothing is installed. A font the device has itself is always used first. When a missing font arrives, the open texts are laid out in it at once.
- **Fonts of This Project...** (the menu of the **Live Sync** button; **Fonts...** in the Live Sync tab of the inspector) lists every font: whether this device has it or it came with the project, whether it is in the project, and the reason when it is not sent. **Send the fonts of this device that the project uses** changes your answer. **Remove from the Project** takes a font out on all devices, and no device sends it again by itself until you press **Allow Again**. A device that is reading only sees the list and changes nothing.
- When fonts are missing on this device, one short message says so when the project is opened. The program never changes a text because of a missing font.

**Backups.** The device that hosts a shared project backs it up **by itself every hour** when something was changed since the last backup (since 0.111.0), with or without an open window, into its own backup folder and by the usual rules (section 15). When the hosting moves to another device, that one goes on from there, and a device that is not connected backs up its own copy in the same way when you write on it. On another device **Request Backup** (the menu, or the inspector's tab) asks the host for one now; the tab shows whether a backup is running, done, waiting, incomplete or failed, and when the last one succeeded. A backup never contains Live Sync's own working files, and a restored backup is a new project, not the shared one. While the host makes a backup you can go on working: the backup is taken from a copy of the project that is whole at one moment, so it never holds half of a change. A backup that could not be made says why and is never shown as done; the backups made before stay. When the drive for the backups on the host is nearly full, every device shows that. **Every other device backs up its own copy** as any project: when the project is closed there (or opened, or saved by hand, as **File > Options > Backup** says on that device) and with **File > Back Up > Back Up Now**, into that device's backup folder. Such a backup holds the copy as it is on that device: what you wrote there and the host has not taken yet is kept by Live Sync, but it is not in this backup. **Snapshots** of a shared project are made by the host as well: taking, renaming, deleting and rolling back work as usual, but they are carried out on the host and need its answer (a roll back needs the document's edit lock, and a snapshot is refused while someone else holds the document). The snapshots appear on every device.

**When the host is lost.** The devices that are allowed to host take over by an order you can set in **Hosted Projects...** (**Move Up**, **Move Down**; desktops by default, a tablet or a reader only when allowed). **Transfer Hosting...** hands hosting to another device that is on, on purpose. Devices that are not members of the project never take over hosting: if one tries, you are told that an unknown device tried and was refused. With two devices, the one that is left takes over after about 30 seconds. With three or more, those that can still reach each other choose the new host among them, two at least; a device that reaches nobody goes on by itself and joins the others again later (since 0.111.0; before, more than half of the devices had to be there, and all the others were read-only). When the old host comes back, it follows the new one, and what was written on it in the meantime is brought together as described under **Writing without a connection**. After about a minute in step it hosts the project again when it is the first in the order.

**When a project's folder was set back.** A shared project belongs into no folder that a backup or a sync program writes to: only Live Sync may change it. If such a program puts an older state of the folder back all the same, or you do so by hand, Live Sync notices it when it starts (since 0.111.0), and a note says so. What the other devices have beyond that state comes back from them. **So an older state of a shared project cannot be brought back by copying its folder:** use **Restore From Backup** instead, which makes a project of its own, or go back to a snapshot of the document.

**When the whole computer was set back,** for example from a system image or a snapshot of a virtual machine, Live Sync notices it when the computer meets another device of the project. It asks you once for each document that differs then. Let the computer connect with another device before you write much in the project: when it has saved as many new changes by then as it had lost, Live Sync can take the one for the other, and a text can be replaced without a question.

**When the host cannot save.** If the host's drive is full or reports an error while a change is saved, the host takes no more changes for the moment, tells its own window, and tries again every 30 seconds; when saving works it goes on by itself (a restart is not needed). Meanwhile every device shows **Problem** with the reason (the host has no free space, or could not save) and keeps what you write, to send it when the host can take it. If the host refuses three times in a row, which takes about 15 seconds, the other devices go on by themselves, as when the host is off, and are brought together with it when it can save again (since 0.111.0).

**When this device cannot save.** If the drive of the device you write on is full, a note says that your last changes are not saved, and the Live Sync button says **Problem** (since 0.111.0). They stay in the window, and saving them is tried again every few seconds; a second note says when it worked. Make room on the drive before you close the project. If you close it all the same, {{APP}} asks first what to do, as for any project that cannot be saved (section 1).

**Recovery drafts.** Until 0.110 every change that could not be sent became a recovery draft on the device that wrote it. Since 0.111.0 it goes into the project or becomes a question (above), and a draft is made only in rare cases: when a change belongs to no state of the project that can be compared, for example after a project's folder was set back to an older state. Drafts are never deleted by themselves, and those of earlier versions stay. **Recovery Drafts...** lists them with the time, the document and the reason, for example "newer than the host's state" or "not sent before the takeover". **Compare** shows the draft beside the document in the Compare view, **Keep as Copy** makes a document of it, with its notes and pictures, **Take Over** puts it into the document (after locking it and taking a snapshot of the present text), and **Delete** removes it after asking.

Since 0.111.0 there are drafts of everything, not of texts alone; the words behind the title say what it is: a mind map, an object, the entry of a document in the binder (its title, its place, its metadata), the labels, statuses and other lists, the settings, or the data of a writing tool. **Take Over** puts such a draft into the project; what it holds then replaces what the project has. The draft of a document's snapshots has **Keep as Copy** instead: each snapshot becomes a document of its own. A text whose document is not in the project any more goes into the Draft folder with **Take Over** as well as with **Keep as Copy**.

**Over the internet (WAN).** Live Sync also reaches your devices outside your local network, through a sync server. The server only helps your devices find each other; no project data ever goes through it, and being online at the same server connects nobody: devices connect only when one invites the other (or when they were paired at home). There are two kinds of server. A **private** one is your own: the install script (every release carries it as `quillbinder-sync-server-<version>.tar.gz`) sets it up on a Linux server and prints a **server code** with a secret, and only devices with the secret may use it. A **public** one has no secret; its address is enough. Sync over the internet is off until you turn it on, and off again each time the program starts unless you keep it on. On the Live Sync page, under **Over the Internet**: **Sync over the internet (WAN)** (Live Sync must be on), **Keep it on after a restart** (for a device that hosts all the time), and the server: **Sync server:** with a field for its host name or IP address (empty at first) and **Paste Server Code...**, which takes the code the install script printed: the server's address, its key fingerprint (kept with the address) and its secret (kept in the system's key store or the Quillbinder wallet, never in a settings file; the key store is asked for it only when the program connects to the server). For a public server of someone's, type its name into the field. **QB official connecting server** chooses the public server of the Quillbinder project, *quillbinder.net*, which needs no code and is open to everyone (since 0.104.0; before, the line below said that it was not open yet). **Legal Notice...** beside it shows what the project says about that server: a hobby project without money or advertising, a purely voluntary service that may be shut off (since 0.106.2), a server that only connects devices, and that it stores nothing (the addresses it needs are held in its working memory only while a device is connected). A line below says whether this device is online at the server, or why not (the server's key does not match the code, the secret was refused, the server does not answer). Since 0.106.2 a server you choose (the official one, a name you type, a server code you paste, or sync over the internet switched on) is checked at once while sync over the internet is on: when it does not answer within about 20 seconds, the line says "The sync server (...) does not answer. Try again later, or set up a sync server of your own." and a link below it, **How to set up a sync server of your own**, opens the download page's part on the sync server in your browser. While sync over the internet is off nothing is checked: the program stays offline. Every device that takes part pastes the same server code, or joins with an invitation, whose code carries it. A project can use a server of its own: **Sync Server...** in the inspector's Live Sync tab chooses between the program's server and one of the project's own (by its server code; kept on this device only).

**Inviting a device over the internet.** A device that is not in your local network joins with an invitation; it does not have to be paired first. On the host, open the project and choose **Invite over the Internet...** in the menu of the **Live Sync** button (it is on when this device hosts the project and sync over the internet is on). The window shows a **join code** (one line that starts with `qbjoin1~`), the same as a **link** (`quillbinder://join?code=...`), and the link as a **QR code**, with **Copy** beside the code and the link. Send the code or the link by a message you trust, or show the QR code to the tablet. A code is good for 10 minutes and for one device; **New Code** makes another one, and closing the window ends the invitation. On the other device choose **Join a Project...** and, under **Join with a Code**, paste the code or the link and press **Join with Code**; on an Android tablet **Scan QR Code...** reads the QR code with the camera (the camera is asked for at the first scan; without a camera, paste the code). Joining turns on sync over the internet on that device and uses the server the code names: the program's, when it is the same, or else the project's own on that device. The host's window then asks whether to let the device in, with its name: **Allow as Editor**, **Allow as Reader** or **Refuse**. Let it in only if you sent the code to that device. With a yes the two devices are paired, the device has that access, and its copy of the project is made as for any join. When the two devices are paired already, only the question is asked, and nothing is paired a second time. A code that was used, that ran out or whose window was closed is refused; so is a device that the host refuses, and nothing is paired then. If the host's window was closed after the code went out, it opens again to ask.

**Invitation links.** The first time you turn on sync over the internet, {{APP}} asks whether invitation links should open its Join window on this device. With a yes it registers itself for these links while sync over the internet is on, and removes that again when you turn it off: on Linux a file `quillbinder-join.desktop` in your own applications folder and the entry for `x-scheme-handler/quillbinder` in your `mimeapps.list`. A link never joins by itself: it opens the Join window with the code filled in, and you press **Join with Code**. A link opened while {{APP}} runs goes to its open window.

**The status icons.** While Live Sync is on, four small marks sit at the bottom of the binder beside the **Live Sync** button (with the binder hidden, at the bottom left of the editor; in focus mode at the bottom left of the screen; the same in the small interface); each has a shape of its own as well as a color, and its tooltip (a tap on a tablet) says it in words: **Online** (a dot in a ring: online at the sync server) or **Offline** (a ring struck through: sync over the internet is off, or the server is not reached); **Local** (a house: the open project's connection runs in your network) or **WAN** (a globe: over the internet); **Host** (a hub: this device hosts the project, and the tooltip says how many devices are connected) or **Client** (a dot tied to a ring: this device works on a copy); **Connected** (two linked rings), **Not connected** (the rings apart) or **Data transfer** (two arrows that move while changes are on their way). With no shared project open only the first mark shows. Windows of another {{APP}} program on the same device show the same icons.

**How the devices find each other over the internet.** Pairing with **Pair a Device...** and joining from the list of **Join a Project...** happen in your local network, as above; a device outside it joins with an invitation (above). From then on a joined device knows its host's address on the internet (the host's signed messages tell it, and it keeps it), and with sync over the internet on at both, it finds the host through the server whenever they are in different networks; the other devices of the project find each other the same way, and when the host changes (handover, failover) or an address changes, the devices join again by themselves. Live Sync syncs only over a direct connection between two devices: when the connection would have to go through the server, the devices do not sync, your changes are kept as drafts (as for any lost connection) and go out once a direct connection is there again. If the server stops while two devices are connected, they go on syncing.

**When no direct connection can be made**, a window **No Direct Connection** opens (at most once a minute for the same device; **Connection Help...** on the Live Sync page opens it at any time). It says what this device knows: whether it is online at the server, its addresses as the network sees them, whether one of them is a public IPv4 or IPv6 address, and that it asks the router to open a port for it (whether the router did is not reported). Then what you can try, on both devices: allow devices to open ports in the router by themselves (UPnP or PCP; on many routers a setting of the port sharing, for each device or for the whole network); turn on IPv6 in the router and on the device; on public Wi-Fi (hotels, trains, cafes), which often blocks direct connections, use another network or a phone's hotspot (a mobile network may block them too, when the provider shares one address among many customers, called CGNAT); otherwise sync in the local network, or keep the project in a cloud folder.

**What is not encrypted.** Live Sync's connections are encrypted (TLS 1.3), and each device is known by its key, not by a name. The files themselves are another matter: a project that is **not** encrypted (section 15) is kept as ordinary files on every device that has a copy, readable by anyone who can read that device's disk, and **ZIP backups of such a project are ordinary ZIP files**, too. Live Sync does not change that. **Use your devices' own encryption** (the whole-disk encryption of your system) and keep backups on an **encrypted drive**. If you want the files themselves locked, encrypt the project before you share it: a shared encrypted project stays encrypted on every device, and a device opens it only when one that has access lets it in. Live Sync's own files in such a project (the list of members, the record of who hosts, the recovery drafts) are kept encrypted the same way and are read again after a restart.

**Switching it off.** Turning off **Turn on Live Sync** stops the listening and the connections; shared projects stay as they are on each device. A shared project that is open in a window then is saved, closed and opened again at once (since 0.106.2): what you typed just before is kept, and the project goes on as described next. A project that this device hosts opens as any project while Live Sync is off (since 0.103.1), with no note: nobody can change it through this device meanwhile, and what you change reaches the other devices when Live Sync hosts it again (they get it as one change of this device). Turning Live Sync on while such a project is open saves and closes it first and opens it again through Live Sync. If another device took over the hosting meanwhile, what you changed is brought together with what was written there when Live Sync runs again (see **Writing without a connection**). A copy of a project that another device hosts stays read-only until you turn Live Sync on again; its note in the status bar names the device that hosts it. To keep a copy as a project of its own, turn Live Sync on and choose **Leave** in its menu. Opening a shared project while Live Sync is off starts nothing: no background program, no listening, no announcing on the network. In a read-only copy the editors (texts and notes), the title field, the inspector's title, synopsis and comments, the corkboard's cards, the outliner's columns and the commands that change the binder (new documents and folders, rename, move, trash, split, merge, import) do not take input, and a note in the status bar says why; the window of such a project is as read-only as one of the Reader role.

### A server on your NAS

**What it is.** {{APP}} Server (since 0.111.0) is a small program without a window for a NAS or another computer that runs all day. It takes part in Live Sync as one more of your devices: it **hosts** the projects you put on it and makes their **backups** on the NAS. You write on any of your devices as always, and none of your other devices has to be on for that. When the server is off, Live Sync goes on between your devices as it does without a server (see **When the host is lost** above).

**What you need.** A NAS with an Intel or AMD processor (x86-64) that can run Docker containers, for example the UGREEN DXP models (DXP2800 and larger). A NAS with an ARM processor (UGREEN's DH models, for example) cannot run it. The server needs room for your projects and their backups on the NAS. Your devices need {{APP}} 0.111.0 or newer to put a project on it.

**Setting it up on a UGREEN NAS.** (**Help > NAS Server and Encryption Guide** shows these steps in more detail, for people who have never used Docker, and copies the compose text for you.) The names of the menus are those that UGREEN describes for its system UGOS Pro in 2026; your version may name something differently. On another NAS the steps are the same, with that system's own Docker app.

1. Open **App Center** on the NAS and install **Docker**.
2. Open **Files** and make a folder `quillbinder` in the shared folder `docker`, and in it two folders: `data` and `backups`.
3. Download the text `compose.yaml` from {{APP}}'s download page and open it in a text editor. It says in notes what each line is for. Four places are yours: the two folders, the password for the setup page, the server's name, and your time zone. If your shared folder `docker` is not on the first volume, change `/volume1` accordingly.
4. In the Docker app choose **Project** and there **Create**. Type `quillbinder` as the name, and paste the whole text.
5. Press **Deploy**. The NAS fetches the server from GitHub by itself (about 80 MB) and starts it. Under **Container** it should be shown as running after a minute or two.
6. Open `http://<address of the NAS>:50575` in a browser, on a computer, a tablet or a phone in the same network. (The address of the NAS is in its **Control Panel** under **Network**, **Network Connection**.) Log in with your password. If you set none, the server has made one: it is in the container's log (**Container**, `quillbinder-server`, **Log**).

**Folders on the large disks.** Many a NAS has its shared folder `docker` on a small, fast drive. The server's two folders may be on any drive, and on two different ones. The projects take little room; the backups are what grows, so it is often enough to put `backups` on the large disks:

1. Make a shared folder there (in **Files** or in the **Control Panel**), for example `quillbinder`, and in it a folder `backups`.
2. Right-click that inner folder in **Files**, choose **Properties** and there **Copy Storage Path Location** (from UGOS Pro 1.18 on). The path begins with the drive, for example `/volume2/quillbinder/backups`.
3. Write it into the second of the two lines in the compose text, in front of the colon: `- /volume2/quillbinder/backups:/backups`. The part after the colon stays.
4. Deploy. On the server's page, **Space on the NAS** shows the size and the free space of both drives: there you see that it is the right one.

If the server runs already, stop it first, copy what is in the old folder into the new one, change the line, and deploy again. The folder `data` moves in the same way, with everything in it. Take a shared folder, not your personal one: a personal folder's path is shown as `/home/<name>/...`, and the Docker app may not take it.

**Letting a device in.** Press **Let a Device In** on the server's page. Within two minutes open {{APP}} on the device: **File > Options > Live Sync > Pair a Device...**, choose the server in the list and press **Pair With Selected Device**. The list shows the server by its **address**, not by its name, until the device is let in; the page tells you the address. If it is not in the list, press **Connect by Address...** and type that address. The page and the device show the same six digits. Press **They Match** on the page and **Codes Match** on the device, but only if they are the same. Do this once for each device. **A device that is let in can open and change every project on the server** that is not encrypted, and put projects on it: let in your own devices only. For your encrypted projects each device needs a tick of its own as well (see **Encrypted projects** below).

**Putting a project on the server.** Open the project and choose **Put on the Server...** in the menu of the **Live Sync** button. The window shows how far it is; you can close it and go on writing. The command is on when Live Sync is on, the project is not shared or this device hosts it, and a server is paired with this device. The server then hosts the project, and your other devices find it under **Join a Project...**. An **encrypted** project can be put on a server that has locks for it (since 0.112.0, see **Encrypted projects** below). Without them {{APP}} says so and leaves the project as it is; you can still share it between your devices.

**The server's page** shows the server's name, your devices, the projects with their state and the time of the last backup, and the free space on the NAS. It never shows any text of your projects. **Back Up Now** makes a backup at once. **Transfer Hosting...** gives a project to one of your devices. **Remove...** takes a device's access away; when the device hosts a project just then, which can happen in the first minute after a start of the server, it gives the project back first, and the page says so. The page is in English or German, as your browser is set.

**Encrypted projects** (since 0.112.0). The device that hosts a project has to read it, so the server is let into an encrypted project like a device, with a key of its own. It keeps that key **locked up**, and it can open the lock only while something is there that is **not on the NAS**. A stolen NAS, or a copy of its disks, then shows nobody your texts. You choose the locks yourself, one, two, or all three; **if you choose more than one, all of them have to be there**:

- **Your own devices.** After every start of the server, any one of the devices that you have ticked on the server's page opens this lock, each with its own key (since 0.112.1; before, only a device with one certain key could). In your home network it does so by itself, usually within a minute, when {{APP}} runs there with Live Sync switched on (it starts by itself on a device that has met the server with its locks open once). When the device is somewhere else, or connected by a VPN, it asks you first. One device once is enough; it may be switched off afterward, and none of them has to stay on for the others: the tablet alone will do.
- **A key file on another device.** A small text file in a folder of another device in your home network: a router with a USB stick, a second NAS, a PC that is always on. While the server can read the file, this lock is open. The server looks for it once a minute. When the file has been gone for ten minutes, the server closes the encrypted projects by itself; when it is back, it opens them again. So you can lock everything by pulling out the stick. The file has to be in your home network, and it does not belong on the NAS itself.
- **A token.** A small board with the chip ESP32-C3, for a few euros, on a USB charger anywhere in your home network, best where nobody looks for it. While it answers the server, this lock is open. The server asks it once a minute, and closes and opens the encrypted projects by the same rule as with the key file: pull the token out, and ten minutes later everything is locked. The token never sees a key or a text. You can pair several tokens; one of them is enough then, and the others are spare ones. How you make one is described under **Making a token** below.

**Setting up the locks.** Every device that uses these projects needs {{APP}} 0.113.0 or newer. (0.112 goes on with projects from before 0.113, and only with those.)

1. If you have used the server before 0.112.0, take the lines `ulimits` and `memlock` of the new compose text into yours, change the number of the version, and deploy again. With these two lines the NAS never writes the server's keys from its memory to a disk. (Without them everything works as well, and the server's page tells you.)
2. Start {{APP}} on each device that should work with these projects. It has to be let in at the server; the key for the lock it makes by itself.
3. On the server's page, under **Encrypted Projects**, press **Set Up Locks...** and choose the locks.
4. For the key file: press **Download a New Key File**, put the file into the folder on the other device, and type its address, for example `\\192.168.1.1\folder\quillbinder-key.txt` (a shared folder of Windows, a NAS, or a router) or `http://192.168.1.1/quillbinder-key.txt`. If the folder needs a user name and a password, type them, too. They lie readable in the server's folder `data`, so best make a user of its own for this folder that may only read. Keep a second copy of the key file in a safe place, away from the NAS.
5. For the token: press **Look for a Token** on the page, and within two minutes press the button **BOOT** on the board, briefly. The page then shows the token with a short name, for example *3F-A2*. If it is not found, type the token's address, which your router shows, and look once more. (A firewall on the NAS has to let the token's answers in: UDP, port 50578.)
6. Under **Your devices**, tick every device that may open the locks, and press **Set Up the Locks**. The server reads the key file and asks the token once before it says that the locks are set up.
7. Open the encrypted project and choose **Put on the Server...**, as for any project. The server gets the key of this one project; no file has to be encrypted anew for it, and the project stays encrypted on every device and on the server. (With a project from before 0.113, {{APP}} first encrypts every file for the server's key as well; with many pictures, sounds, or videos that takes a while, and you can go on writing.) In the lists of devices the server appears a second time then, with "(encrypted)" behind its name.

**Making a token.** You need a board with the chip ESP32-C3 and a USB cable that carries data (the light and the button are set for the small boards called "ESP32-C3 Super Mini"; on others the light can work differently). The board only knows Wi-Fi with 2.4 GHz.

1. Install the Arduino IDE (arduino.cc) on a computer. In its **Boards Manager**, search for *esp32* and install **esp32 by Espressif Systems**, version 3.3 or newer. It is large. If the list has only an older one, first put this address into **Additional Boards Manager URLs** in the preferences of the Arduino IDE: `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. Open a new sketch, delete what is in it, and paste the whole text of the file `quillbinder-token.ino` (**Help > NAS Server and Encryption Guide** has a button that copies it; it is also [in the source code of {{APP}}](https://github.com/Shelin-boop/Quillbinder_Collection/blob/main/nas-server/token/quillbinder-token/quillbinder-token.ino)).
3. Connect the board, and choose under **Tools**: the board **ESP32C3 Dev Module**, the board's port, and **USB CDC On Boot: Enabled**. Then press **Upload**. If the upload does not begin, hold the button **BOOT** while you plug the cable in.
4. The board now opens a Wi-Fi of its own, called *Quillbinder Token* with its short name behind it, and its light is on with a short gap every second. Join this Wi-Fi with your phone or computer; its password is `quillbinder`. A page opens by itself; if none does, open `http://192.168.4.1` in the browser (on a phone, switch mobile data off for that moment).
5. Choose the Wi-Fi of your home network on the page, type its password, and press **Connect**. Within half a minute the page says that the token is in the Wi-Fi. Should the page go away meanwhile, look at the light: slowly on and off means that it has worked. The token's own Wi-Fi is then switched off, and nobody can open the page any more.
6. Put the board on a USB charger, away from the NAS. Its light goes on and off slowly: it waits for its server. Go on with step 5 of the list above.

| The token's light | What it means |
| --- | --- |
| on, with a short gap every second | its own Wi-Fi is open: choose your Wi-Fi on its page |
| two short flashes every second | it looks for your Wi-Fi |
| slowly on and off | it is in the Wi-Fi and not paired with a server yet |
| blinks quickly | **BOOT** was pressed; a server can pair with it for two minutes |
| on for five seconds | it has just been paired |
| off, a flash once a minute | all is well; the server asks |

**Another Wi-Fi, or a new password for it:** hold **BOOT** for five seconds, until the light goes on, and let go. The token opens its own Wi-Fi again for ten minutes. It stays paired, and it keeps the old Wi-Fi until another one has worked.

**All new:** hold **BOOT** for ten seconds, until the light goes out again. The token forgets the Wi-Fi, its server, and its number, and no server can open its lock with it after that.

The password of your Wi-Fi lies in the board, readable for somebody who has the board and the tools for it. The password of the token's own Wi-Fi is the same for every token, and it counts only for the minutes in which you set it up. If you want another one, change it at the top of the text before you upload it.

**The devices that you tick** may open the locks, each with its own key. A device without a tick cannot, but it can still write in an encrypted project on this server when one of your devices lets it in there: who opens a project is decided in the project (**File > Options > Encryption > Devices...**), not on the server. Only the public parts of the devices' keys are on the server. When you tick a device later, or take a tick away, press **Change the Locks**.

**Projects from before 0.113** that you have not changed over go on as in 0.112.1: they are for the ticked devices alone. The server encrypts them to the keys of all these devices, and once more when the ticks change, which takes a while with many pictures, sounds, or videos. **Change Over...** (section 15) works while the project is on the server: the server keeps the old version as well, and its page offers **Delete the Old Version...** for it.

**Locks that were set up with 0.112.0** know one key only and work as before. Press **Change the Locks...** once and tick your devices.

**While the locks are closed** the server does nothing with your encrypted projects. Your devices go on with them among themselves, as when the server is off, and the server catches up when it opens. The page says which lock is missing. Projects that are not encrypted are not touched by this. The backups of an encrypted project are encrypted; a device that has access to the project, or the six words of its recovery sheet, opens them.

**When a lock is lost** (the key file is gone for good, its device or the only token is broken), press **Emergency Opening...** on the server's page and then **Ask My Devices**. {{APP}} asks on the devices that you had ticked; press **Allow** on one of them, but only if you have just pressed that button yourself. The server then opens the encrypted projects until it starts the next time. Set up new locks in that time (**Change the Locks...**). When the locks cannot be opened at all, nothing of your text is lost: your devices have their own copies, and the six words open every backup.

**Changing the locks** is possible while they are open: **Change the Locks...**. An old copy of the NAS still opens with the locks it was made with. When the device with the key file was stolen, set up new locks with a new key file. When a token was stolen, press **Take Off the List** for it on that page and then **Change the Locks**. When one of your devices was stolen, press **Remove...** for it on the server's page, and then **Change the Locks** on that page: its key opens no lock there any more. Take its access to each of your encrypted projects away, too: **File > Options > Encryption > Devices... > Remove...**, on one of your other devices. When the NAS itself was stolen, delete the key file, hold **BOOT** on every token for ten seconds, and press **Remove** for the server on the Live Sync page of each device.

**What the locks do not do.** They protect a NAS that is switched off, stolen, or copied. They do not protect against somebody who gets into the running NAS while the locks are open: the key is in its memory then. Somebody who has a copy of the NAS **and** is in your home network, or has your token as well, can open the lock of the token. The titles of your encrypted projects can be read in the names of their folders on the NAS.

**The backups** are ordinary {{APP}} backups: ZIP files with the project's title, the date and the time in their names, all in the folder `backups` (those of an encrypted project are encrypted, and their names show its short number in place of the title). The server keeps the last 25 of each project, and beside them one of each day for 30 days; `QUILLBINDER_KEEP_BACKUPS` in the compose text sets another number, and 0 keeps them all. To go back to one, copy it from the NAS to your computer and restore it there as any backup (section 15).

**Taking a project off the server.** On the server's page choose **Transfer Hosting...** and one of your devices. Then set the server to **None** in **Hosted Projects...** on that device. A little later the project is gone from the server's page. Nothing is deleted: the server's last copy and the backups stay on the NAS until you delete them. A project has to be taken off the server, and its sharing ended, before you encrypt or decrypt it. An encrypted project gets a new key when you set the server to **None**, and your other devices get it by themselves: what you write from then on cannot be read with anything that is still on the NAS. (A project from before 0.113 keeps its key; a file of it stays readable for the server's key until it is written the next time.)

**When the NAS is full**, the server takes no more changes. Your devices show **Problem**, keep what you write, and send it as soon as there is space again; the server's page says so as well.

**What the server is not:**

- **No second place for your backups.** The projects and their backups are on the same NAS: a fire, a thief, a broken NAS or a virus on it takes both. Copy the backup folder regularly to another place, such as a USB drive that you unplug afterward, or another NAS.
- **Not a shared folder.** Never open, move or change anything in the server's folder `data`, and never open a project there over a network share. The files are the server's own working copies, and two programs that write to them at once can damage them. Put a project on the server with the command above, and open it with **Join a Project...**.
- **Not for the internet.** The setup page is plain HTTP without encryption: whoever can read your network's traffic can read the password while you log in. Use it in your home network only, and never open its port 50575 in your router. The projects themselves always travel encrypted. (To write from elsewhere, connect to your home network with a VPN of your router or your NAS.)
- **Not protected against the NAS itself.** A project that is not encrypted lies on the NAS as it is; for the others see **Encrypted projects** above. The server's key, the one your devices know it by, is an ordinary file in `data/keys` that only the server's user on the NAS may read, because a NAS that starts by itself has nobody to type a password. Whoever has administrator rights on the NAS, or a copy of the folder `data`, can read the projects that are not encrypted and pretend to be your server. The password you wrote into the compose text can be read by everyone who may open the NAS's Docker app. If the NAS is stolen, press **Remove** for the server on the Live Sync page of each device.

**Updating it.** In the compose text the name of the image ends with the first two numbers of the version, for example `0.112`. Keep them the same as those of {{APP}} on your devices. When your devices get a new second number, write it there as well (in the Docker app under **Project**) and deploy again; the NAS then fetches the new server. Within the same two numbers only corrections come (0.112.1, for example): the Docker app of a UGREEN NAS notices them and offers the update under **Project**. The projects, the paired devices and the backups are in your two folders and stay.

**A NAS without internet access.** Download the file `quillbinder-server-<version>-docker-image.tar.gz` from {{APP}}'s download page as well, copy it into a folder on the NAS (the Docker app can only choose files that lie there), and import it in the Docker app as a local image (under **Image**) before you press **Deploy**. For an update, import the new file first and deploy again. After the import, the copy on the NAS may be deleted.

**Moving it to another NAS.** Stop the server, copy both folders, and start it there with the same compose text. Never let two servers run from copies of the same `data` folder: your devices could not tell them apart.

## Credits and license

- Main Developer: Claude.AI w. Opus 5.5 Extra

{{APP}} is free software under the GNU General Public License, version 3 or (at your option) any later version (GPL-3.0-or-later), since version 0.100.0: anyone may use, copy, change, and pass it on, as long as copies and changes stay under the same license and come with their source code; the NOTICE file names the project and its source; without warranty. Versions from 0.80.0 to 0.99.x were published under the Apache License 2.0 and versions up to 0.70.0 under the Zero-Clause BSD license (0BSD); copies of those versions stay under the license they came with. The About window (in the Help menu) shows the version and the license; its tab **AI models** lists the license of every AI model.

{{APP}} uses parts of other projects (Qt, Hunspell, ICU, the Breeze icons, and the other libraries inside the AppImage), each under its own license. **Help > Third-Party Licenses** (also a button of the About window) lists them with their full license texts; the same texts are inside the AppImage, in *usr/share/doc/quillbinder/licenses*. The source code of each, exactly in the version used, is in the release **Third-party source code** of the project page (https://github.com/Shelin-boop/Quillbinder_Collection/releases/tag/third-party-sources); the window names the file for each library, and the license notes of the add-ons do the same for theirs.

Scrivener and Scapple are names of products of Literature & Latte. {{APP}} is an independent program, not made by or connected with Literature & Latte; it reads and writes their file formats so that your projects can move between the programs.
