# Quillbinder for Windows

**A writing studio for authors of novels and other long-form texts.** Quillbinder aims to provide every tool that supports authors in planning, organizing, writing, revising and completing their work, without writing the story for them. AI is optional and serves only to support the author. The studio can be used entirely offline and without AI, although AI-dependent functions will then be unavailable. Free and open source.

## Download for Windows

**[Download Quillbinder 0.114.0 for Windows 11 (64-bit)](https://github.com/Shelin-boop/Quillbinder_Collection/releases/download/v0.114.0-windows-beta/Quillbinder-0.114.0-full-beta-windows-x64-setup.exe)**

Run the full installer to install or upgrade; your settings and add-ons stay. Quillbinder 0.109.0 for Windows does not find this version by itself: run this installer once. [Release notes and signed checksums](https://github.com/Shelin-boop/Quillbinder_Collection/releases)

**Quillbinder is beta software**: 1.0.0 will be its first stable version. Keep backups of your projects, and a copy of your manuscripts outside the program.

<!-- TRAILER: the address GitHub gives the uploaded video, on a line of its own; until then the picture: -->
![The main window of Quillbinder with its Welcome project](docs/images/main-window.png)

- **Runs on** Windows 11, 64-bit.
- **Works completely offline.** No account, no tracking. A few functions use the internet, and [each one is your choice](#internet).
- **AI is optional.** Quillbinder was made with AI and can [use AI if you want](#ai), but it does not write your story. That you have to do yourself. Quillbinder just supports you in the best possible way.

## Development status

Linux Quillbinder is the master version. Matching main and sub-version numbers require complete functional, look-and-feel and interoperability parity. Windows bugfix numbers are independent. See the [project mandate](PROJECT.md).

Windows 0.114.0 follows Linux 0.114, the master line of the Quillbinder Collection. Back up your work before upgrading and read the [migration notes](MIGRATION.md).

## What it can do

See the complete feature overview in [English](docs/index.html) or [Deutsch](docs/de/index.html).

**Plan**
- **Binder, corkboard, and outliner**: your book in as many pieces as you like, moved around with the mouse
- **Mind maps** for every document, and **object sheets** for characters, places, and things
- **Labels, keywords, and collections** to keep track of it all

**Write**
- **Combined text**: read and edit many scenes as one
- **Comments, footnotes, and sticky notes**, tables and pictures, styles and page view
- **Two editors** side by side, **focus mode** without distractions, word targets
- **Scripts** for film, stage, and comics

**Finish**
- **Compile** to Word, PDF, and e-book
- **Compare and Transfer**: the manuscript comes back from your editor, and you choose which changes to keep
- **Import** from Word, LibreOffice, Markdown, and web pages; Scrivener 3 projects can be imported or worked on directly

**Keep it safe**
- **Automatic saving, backups, and snapshots**. **Check and Clean Up** lists every passage that stands only in an old copy, and makes the project and its backups small again.
- **Standard OpenPGP encryption** for Quillbinder-format projects and backups (AES-256). Every project that you encrypt gets a key and a recovery sheet of its own. The six words on the sheet open the project and its backups, also without Quillbinder, with compatible tools such as GnuPG, which comes with Gpg4win.
- **No file-format lock-in:** unencrypted manuscript files are ordinary Markdown or RTF; encrypted files can be decrypted independently. Keep your recovery sheets safe.

**Make it yours**
- **English and German** for the program interface; extensible localization and spelling support according to the Linux functional baseline
- **Themes, profiles, toolbars, and shortcuts**, and a zoom for every part of the window
- **Synced folders:** Keep projects in a folder synchronized by your own service, such as OneDrive, Dropbox, Nextcloud or Syncthing. Quillbinder detects conflicting changes, warns about open projects and preserves conflicting versions where possible; it does not transfer these folder files itself. Close the project and let the sync service finish before switching devices. A project that you share with Live Sync does not belong in such a folder; the program tells you when one lies there.
- **Live Sync:** For live collaboration, Quillbinder also supports its own direct, encrypted device-to-device synchronization. Pair devices on the local network; internet invitations require a connection server such as quillbinder.net or your own server. The server helps devices find each other; project data travels directly between devices. A direct connection must be possible.

## Internet

You can plan, write, and finish a book without any connection. These functions use one:

| Function | What it does | From the start |
|---|---|---|
| Check for updates | Fetches one small file, at most once a day, and sends nothing about you | On; the first start asks you |
| Downloads | Updates, more spelling dictionaries, AI models | Only when you click |
| Import of a web page | Fetches that page | Only when you click |
| Live Sync | Direct encrypted device-to-device connections; internet invitations need a connection server, not cloud storage | Off |

The whole list, with what is sent to whom: [SECURITY.md](SECURITY.md).

## AI

Four functions work with AI models:

- **Read Aloud** reads your text to you.
- **Speech Transcription** writes down what you say.
- **Handwriting** turns your pen strokes into text.
- **Translation Helper** suggests translations and looks for mistakes.

All of it runs on your own computer, and your text is sent nowhere. No model comes with the program: if you do not download one, no AI runs.

## Feedback

Reports from real use help the most. You need a GitHub account; write in English or German.

- [Report a problem](https://github.com/Shelin-boop/Quillbinder_Collection/issues/new?template=bug-report.yml). Please do not attach your manuscript: everyone can see it.
- [Propose a function](https://github.com/Shelin-boop/Quillbinder_Collection/issues/new?template=feature-request.yml), or [talk about an idea](https://github.com/Shelin-boop/Quillbinder_Collection/discussions).
- A security problem: please not in public, see [SECURITY.md](SECURITY.md).

## More to read

- [User manual](docs/manual.md) and [Quick Start Guide](docs/quick-start.md), also in the program's Help menu
- [Why things are the way they are](docs/design-decisions.md)
- [Your own sync server](packaging/server/README.md)
- For programmers: [building Quillbinder](docs/building.md), [contributing](CONTRIBUTING.md)

## License and credits

GNU General Public License, version 3 or later ([LICENSE](LICENSE)). The parts of other projects: [THIRD-PARTY.md](THIRD-PARTY.md), with their [source code](https://github.com/Shelin-boop/Quillbinder_Collection/releases/tag/third-party-sources).

Main Developer: Claude.AI w. Opus 5.5 Extra

Quillbinder is an independent program. It is not made by or connected with Literature & Latte, the maker of Scrivener and Scapple. It reads and writes their file formats, and contains no code, files or pictures of those programs.
