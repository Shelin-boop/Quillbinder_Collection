# Build on Windows

The upstream Windows build used Windows Server 2025 machines (`.github/workflows/windows.yml` for the work
branches, `release-windows.yml` for a release), with Microsoft's C++ compiler (MSVC 2022) and The Qt Company's Qt 6.12.1 for
it. Everything runs through one script, `packaging/windows/win-ci.sh`, in Git Bash; a build on your own Windows computer
takes the same steps:

- Visual Studio 2022 or its Build Tools with "Desktop development with C++" (MSVC for x64, CMake and Ninja come with it),
  Git for Windows (Git Bash), Python 3, 7-Zip on the PATH, Inno Setup 6 (the setup programs; `win-setup.sh` installs it
  with Chocolatey when it is missing), and Rust (`rustup`; the WAN library of Live Sync and the small voices' engine are
  Rust, and each names its toolchain in `rust-toolchain.toml`).
- Qt: `bash packaging/windows/win-qt.sh 6.12.1 C:/Qt` installs `C:/Qt/6.12.1/msvc2022_64` (aqtinstall, with Qt PDF,
  Qt Multimedia and Qt Image Formats); `QT_ROOT_DIR` names that folder for the build.
- Hunspell and zlib: vcpkg (`VCPKG_INSTALLATION_ROOT`), moved to the pinned commit by `packaging/windows/win-vcpkg.sh`
  and installed with the triplet `x64-windows-static-md` and the ports of `packaging/windows/vcpkg-ports`, as the step
  "Hunspell and zlib" of `windows.yml` does it.
- Then, in a command window where Visual Studio's `vcvars64.bat` has run:
  `"C:\Program Files\Git\bin\bash.exe" packaging/windows/win-ci.sh results`.

Without `QB_WIN_STAGE` the script makes a test build (test switches on): the program, its add-ons, the program update,
the zip and the setup, then the checks and the suites of `packaging/windows/win-tests.sh`; `QB_WIN_STAGE=release` makes a
build without test switches, as a release has it. `results/summary.txt` says what each step did. The program's text font
(Noto Serif, under the SIL Open Font License) comes from `packaging/windows/fonts`, checked by its SHA-256 sums; it goes
into the program folder's `fonts` folder.

The referenced upstream workflows are intentionally not installed here. Do not copy or run them as-is. Use the existing Windows scripts as reference, and establish a short Windows-only build before enabling CI. The scripts have not yet been validated in this repository.
