# Quillbinder

**A writing studio for novels and other long texts.** Plan, write, revise, and make a book of it, all in one program. Free and open source.

<!-- TRAILER: the address GitHub gives the uploaded video, on a line of its own; until then the picture: -->
![The main window of Quillbinder with its Welcome project](docs/images/main-window.png)

- **Runs on** Android tablets. This is the Android version; Quillbinder for computers is made apart and shares projects
  with it.
- **Works completely offline.** No account, no tracking. A few functions use the internet, and [each one is your choice](#internet).
- **AI is optional.** Quillbinder was made with AI and can [use AI if you want](#ai), but it does not write your story. That you have to do yourself. Quillbinder just supports you in the best possible way.

## Download

**[The download page](https://shelin-boop.github.io/Quillbinder_Collection/)** says how to install the app.

| System | What you need | Download |
|---|---|---|
| **Android** | A tablet with Android 9 or later, 64-bit ARM; best with a keyboard and a mouse | [The app](https://github.com/Shelin-boop/Quillbinder_Collection/releases/download/v0.113.0-android-beta/Quillbinder-0.113.0-beta-android-arm64.apk) |

**The app is one file**, the APK: a new version comes as a new APK, which installs over the old one and keeps your settings. The engines of the AI functions, their models and voices are downloaded in the app when you choose them. More: [all files of this version](https://github.com/Shelin-boop/Quillbinder_Collection/releases/tag/v0.113.0-android-beta), [what is new](docs/CHANGES.md).

**Sharing a project with a computer:** a tablet and a computer work on the same project when their versions have the same first two numbers (0.113 here).

**Quillbinder for Android is beta software**: 1.0.0 will be its first stable version. Keep backups of your projects, and a copy of your manuscripts outside the app.

## What it can do

**Plan**
- **Binder, corkboard, and outliner**: your book in as many pieces as you like, moved around with the mouse or a finger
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
- **Automatic saving, backups, and snapshots**
- **Encryption** of projects and backups, every project with a key of its own, and six words on paper for the day when all devices are gone
- **Plain files**: your texts can be read without Quillbinder, unless you encrypt them

**Make it yours**
- **English and German**, for the app and its spelling check
- **Themes, profiles, toolbars, and shortcuts**, and a zoom for every part of the window
- **Live Sync**: the same project on your tablet and your computer

## Internet

You can plan, write, and finish a book without any connection. These functions use one:

| Function | What it does | From the start |
|---|---|---|
| Check for updates | Fetches one small file, at most once a day, and sends nothing about you | On; the first start asks you |
| Downloads | Updates, AI models and voices | Only when you click |
| Import of a web page | Fetches that page | Only when you click |
| Live Sync | Connects your own devices, at home or over the internet; your text is encrypted on its way | Off |

The whole list, with what is sent to whom: [SECURITY.md](SECURITY.md).

## AI

Four functions work with AI models:

- **Read Aloud** reads your text to you.
- **Speech Transcription** writes down what you say.
- **Handwriting** turns your pen strokes into text.
- **Translation Helper** suggests translations and looks for mistakes.

All of it runs on your own tablet, and your text is sent nowhere. No model comes with the app: if you do not download one, no AI runs.

## Feedback

Reports from real use help the most. You need a GitHub account; write in English or German.

- [Report a problem](https://github.com/Shelin-boop/Quillbinder_Collection/issues/new?template=bug-report.yml). Please do not attach your manuscript: everyone can see it.
- [Propose a function](https://github.com/Shelin-boop/Quillbinder_Collection/issues/new?template=feature-request.yml), or [talk about an idea](https://github.com/Shelin-boop/Quillbinder_Collection/discussions).
- A security problem: please not in public, see [SECURITY.md](SECURITY.md).

## More to read

- [User manual](docs/manual.md) and [Quick Start Guide](docs/quick-start.md), also in the app's Help menu
- [Why things are the way they are](docs/design-decisions.md)
- [Your own sync server](packaging/server/README.md)
- For programmers: [building Quillbinder](docs/building.md), [contributing](CONTRIBUTING.md)

## License and credits

GNU General Public License, version 3 or later ([LICENSE](LICENSE)). The parts of other projects: [THIRD-PARTY.md](THIRD-PARTY.md), with their [source code](https://github.com/Shelin-boop/Quillbinder_Collection/releases/tag/third-party-sources).

Main Developer: Claude.AI w. Opus 5.5 Extra

Quillbinder is an independent program. It is not made by or connected with Literature & Latte, the maker of Scrivener and Scapple. It reads and writes their file formats, and contains no code, files or pictures of those programs.
