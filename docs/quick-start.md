# {{APP}} Quick Start Guide

{{APP}} is a writing program for long texts. If you have worked with other binder-based writing programs, most of it will feel familiar: a binder on the left, the editor in the middle, an inspector on the right, and Compile at the end. This guide shows where the important settings are and sums up what {{APP}} can do. The full manual is under **Help > User Manual** (**F1**; it has a contents list and a search); a short tour of the features you may not know yet is in **Help > Welcome Project**.

---

## Starting

- When no project is open, the **start window** offers **New Project** (with templates such as Blank, Novel, Short Story, and Nonfiction Book), **Recent Projects**, **Open Other…**, and **Import Scrivener Project…**.
- {{APP}} saves by itself a few seconds after you stop typing. **Ctrl+S** saves at once.
- The first time {{APP}} starts, it opens the **welcome project**, saved in your *Documents* folder. Delete it whenever you like; **Help > Welcome Project** makes a fresh one.

---

## Where the important settings are

| What you want | Where |
|---------------|-------|
| **Dark mode** or another color theme | **View > Themes**: Dark Mode, Midnight, Sepia, Slate, Ocean, High Contrast, Light, or Default (follows your desktop). The change takes effect at once. |
| Colors and fonts of each part of the window | **File > Options > Appearance** (or **View > Themes > Colors and Fonts…**), or a right-click on the part (**Appearance**). Every project keeps its own look; the list at the top chooses this project or new projects. |
| Your own theme | **View > Themes > Save Current Look as Theme…**; **Manage Themes…** exports and imports *.qbtheme* files. |
| Interface font, toolbar icon size, the full path in the title bar | **File > Options > Appearance > General Interface** |
| The text column: fixed width, paper color, width, border beside the text | **File > Options > Appearance > Main Editor**, or a right-click on the paper |
| The project's settings in a file, and back into this or another project | **Project > Save Project Settings to File…** / **Load Project Settings From File…** |
| Font and paragraph formatting of **new** projects | **File > Options > Editing > Formatting** ("Use Formatting in Current Editor") |
| Font and paragraph formatting of **this** project | **Project > Project Settings > Formatting** |
| Zoom | **Ctrl+mouse wheel** over any part of the window: each part keeps its own zoom. Start values: **File > Options > Editing**. |
| Toolbars | **View > Toolbars > Customize Toolbars…** (or right-click a bar) |
| Where the toolbars stand: in rows, at the window's edges, at the sides of the binder, the editor and the inspector | Drag a toolbar by its grip, or right-click it: **Place This Toolbar**; **View > Toolbars > Reset Toolbar Places** |
| The icon bar | **View > Toolbars > Icon Bar**; **Choose Icons for the Icon Bar…** (**Save as Standard Set** keeps your set in the profile) |
| Full screen, without the menu bar | **View > Full Screen** (**Ctrl+Shift+F11**; **Esc** leaves it); whether it starts so again: **File > Options > General > Startup** |
| Keyboard shortcuts | **File > Options > Keyboard** (search, press new keys, export and import); **Help > Keyboard Shortcuts…** lists them |
| Find a command in the menus | **Help > Find Command…** (type part of its name; Return runs it) |
| Window layouts | **View > Layout** (seven built in; save your own) |
| Autosave, recent projects, author information | **File > Options > General** |
| Backups | **File > Options > Backup** (when, how many, where); **File > Back Up** makes one now |
| Spelling and corrections while typing | **File > Options > Corrections** |
| Where links open, the Return key, focus mode, playback | **File > Options > Behaviors** |
| Import and export settings | **File > Options > Sharing** |
| Mind maps, objects, add-ons, crash reports | **File > Options > Extras** |
| Labels, status, section types, custom metadata, special folders | **Project > Project Settings** |
| Options for one project only | **File > Options**, **Settings for: This project** at the top; whether projects' own settings come first: **File > Options > General** |
| Take your settings to another computer | **File > Options > Manage > Export Profile… / Import Profile…** |
| Everything back to the standard | **File > Options > Defaults** (your projects, themes, layouts, and shortcuts stay) |

---

## What {{APP}} can do

### Writing and organizing

- **Binder, editor, inspector**: documents and folders of any size, synopsis and notes, labels and status, keywords, custom metadata, bookmarks, snapshots, comments and footnotes (beside the text or inline).
- **Three views** of a folder: **Combined Text** (**Ctrl+1**, all its documents as one continuous text you can edit), **Corkboard** (**Ctrl+2**, index cards, freeform, label threads), and **Outliner** (**Ctrl+3**).
- **Two editors** side by side or one above the other, **copyholders** inside an editor, **Quick Reference** windows, **focus mode** (**F11**), page view, the ruler, styles, revision mode, scriptwriting (screenplay, stage play, comic), targets, statistics, and writing history.
- **Search**: quick search, project search, **Project Replace**, and **Find by Formatting**; saved searches become collections.

### Your projects: two formats

- A **{{APP}} project** is a folder: every document is an ordinary text file, as **Markdown** (the standard) or **RTF**, so your writing stays readable without the program.
- **Import Scrivener Project…** (**File > Import**) makes a {{APP}} project from a Scrivener 3 or 2 project and leaves the original untouched.
- **Working in Scrivener format**: open the *.scrivx* file of a Scrivener 3 project and choose **Work in Scrivener Format**. {{APP}} then saves into the *.scriv* folder, so the project stays readable by Scrivener. **File > Save As…** saves a project in the other format (or under another name), and **File > Export** saves a copy that leaves the project you work on as it is.

### Getting text in and out

- **Import**: Word (*.docx*), LibreOffice (*.odt*), RTF, plain text, Markdown, Fountain and Final Draft scripts, pictures, PDF files, audio and video. **Import and Split…** cuts a long file into documents, also at its headings (.docx, .odt, .md) with a preview of the binder it makes. **Documents > Group** puts the selected items into a new folder.
- **Compile** (**Ctrl+Shift+E**): Word, PDF, and e-book built in; Fountain and Final Draft for scripts; LibreOffice, Pandoc, and Markdown formats as plugins. Compile formats, section types, front and back matter, replacements, and a preview.
- **Compare and Transfer** (**File > Compare and Transfer**): when a manuscript comes back from an editor as a Word or LibreOffice file, {{APP}} shows what differs and takes over the side you choose, chapter by chapter or change by change. The project gets snapshots first; a Word copy gets tracked changes.
- **Export** documents as files, and **print** texts, index cards, and the outline.

### Beyond the usual

- **Mind maps**: a board of notes, lines, and arrows for every document and folder (the **Mind Map** button of the inspector). **Help > Mind Map Help** shows how it works.
- **Objects**: characters, locations, environments, points of interest, weather, and categories of your own, each with a sheet of fields and links between them (the **Objects** button of the inspector, or **Window > Objects**).
- **Tables and pictures**: **Insert > Table…** with ready-made designs or your own, **Format > Table** for rows, columns, merged cells, and colors; pictures beside the text with the text flowing around them, captions, and descriptions that e-books and Word files keep as alt text (right-click a picture, **Picture…**).
- **The icon bar**: up to ten document icons, one click each. **Documents > Change Icon** also makes icons from text or from your own pictures.
- **Zoom per part**: binder, editors, inspector parts, corkboard, outliner, and mind maps each keep their own zoom.
- **Places kept**: every document opens where you left the cursor, also after reopening the project.
- **Fonts**: **Format > Font > Install Font Files…** adds fonts without leaving the program.
- **Safety**: autosave also while you type on, backups, a spare copy of the project file, crash and freeze reports (**Help > Troubleshooting and Development > Crash Reports…**), and **Help > Troubleshooting and Development > System Information**.
- **Sticky notes**: notes at the edge of the editor, for one document, the project, every project, or a place in the text (**Insert > Sticky Note…**, **Window > Sticky Notes…**).
- **Four helpers with AI models**, which run on your computer and are off until you set them up: **Read Aloud** reads your text to you (**File > Options > Read Aloud**), **Speech Transcription** writes down what you say, **Handwriting** turns pen strokes into text, and **Translation Helper** suggests translations and finds mistakes (**Edit > Writing Tools**).
- **Encryption**: a project and its backups that only the devices you let in open (**File > Options > Encryption**, **Encrypted project**), with six words on paper for the day when all devices are gone. **Help > Encryption of Projects** explains it on one page, and decrypts a project or a backup when you want that.
- **Live Sync** (off until you turn it on in **File > Options > Live Sync**): keeps one project the same on your devices, at home or over the internet. Pair the devices once (**Pair a Device...**: compare the six digits on both), then choose **Share This Project...** in the menu of the **Live Sync** button at the bottom of the binder and **Join a Project...** on the other device. You can write on every device at any time, also without a connection; they bring everything together when they meet again. The files of a project that is not encrypted, and its ZIP backups, are not encrypted by Live Sync: use your devices' own encryption (section 21 of the manual).
- **{{APP}} Server** for a NAS: it keeps your shared projects and makes their backups while your other devices are off, encrypted projects as well, with locks that are not on the NAS. **Help > NAS Server and Encryption Guide** shows every step and copies the texts you need.

### Updates and add-ons

{{APP}} looks for a new version once a day when it starts and sends nothing about you (**Help > Add-ons and Updates > Check for Updates at Startup** switches that off; **Check for Updates Now** looks at once). Updates come as small package files (*.qbpkg*), on the Releases page of the project page (https://github.com/Shelin-boop/Quillbinder_Collection/releases) next to the AppImage. **Help > Add-ons and Updates > Add-on Manager…** lists the parts of the program, such as Sticky Notes, the Name Generator, the Scratch Pad, Text Statistics, and the import of web pages and old Word files, switches them on and off, and goes back to an earlier program version if an update does not suit you. The **full version** of the AppImage (*...-full-{{LABEL}}-x86_64.AppImage*) also has the extra audio and video formats and the engines of the AI functions; the AI models and more spelling dictionaries are downloads of their own, which come only when you ask for them. An add-on from someone else is a *.qbpkg* file: **Help > Add-ons and Updates > Install Update or Add-on…** (or double-click the file).

---

## Help

- **Help > User Manual** (**F1**): every function, with the menu paths; F1 opens the part that fits what you are looking at, and **Ctrl+F** in its window searches the text.
- **Help > Welcome Project**: a short project that shows the features listed under "Beyond the usual" and lets you try them.
- **Help > Mind Map Help**: notes, lines, arrows, and shapes, with pictures and a practice board.
- **Help > NAS Server and Encryption Guide**: a server for your projects on your NAS, encryption, the locks, and the token (ESP32), step by step.
- **Help > Encryption of Projects**: what encryption does, what to do when something is lost, and **Decrypt a Project...**.
- **Help > List of All Placeholders** and **Help > Keyboard Shortcuts…**
- **Help > Third-Party Licenses**: the licenses of the parts of other projects that {{APP}} uses.
- **Help > About {{APP}}**: the version and the license. {{APP}} is free software under the GNU General Public License (GPL), version 3 or later.
