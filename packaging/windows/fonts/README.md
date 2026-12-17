# Noto Serif for the Windows program

The program's text font on Windows (item 300 of Windows 0.106.0): a fresh Windows has none of the fonts the program
looks for first (`text/DisplayFormat.cpp`: Noto Serif, Liberation Serif, DejaVu Serif), so a new project got Times New
Roman there while Linux shows Noto Serif. These four files go into the program folder's `fonts\` (and into the
program update, which runs from `data\core\<version>`); `ui/FontInstall.cpp` loads them for the program alone at its
start. Nothing is installed into Windows.

- **What**: Noto Serif, the four faces Regular, Bold, Italic and Bold Italic, unchanged.
- **Made by**: the Noto Project Authors (Google); <https://github.com/notofonts>.
- **Taken from**: Ubuntu 24.04's package `fonts-noto-core` 20201225-2 (`usr/share/fonts/truetype/noto/`), which carries
  the Noto fonts of 2020-12-25 unchanged.
- **License**: SIL Open Font License 1.1 (`OFL.txt` beside them; the Windows license list names it).
- **SHA-256** (`fonts.sha256`, checked by `packaging/windows/win-ci.sh` before the files are copied):

```
9d7583b7dc9e812afd32a14280c5cac3160012efe50c8d08938f4fea266ff67f  NotoSerif-Regular.ttf
0af0ff2be8f84910fb21ec5fe1b6b7395e3073250502a334baf6ca2f860c88fe  NotoSerif-Bold.ttf
bc25600aa27cd409e1e5b3d86340df3a329bb860fcfbe57a03a95070b229e1b0  NotoSerif-Italic.ttf
78a6d685e5690b7dcda0f336b689193afc03b6bab5cf18fc1a9ecc3aa0600059  NotoSerif-BoldItalic.ttf
```
