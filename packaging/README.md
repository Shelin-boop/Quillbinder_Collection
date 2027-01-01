# Packaging: building the downloads

This is the Android line (since 2026-12-17 Linux, Windows and Android are code bases of their own; since Android 0.109.0
this line holds Android's parts alone). How the APK and its packages are built and checked is here:

| Folder | What is in it |
|--------|---------------|
| `android/` | The build of the trial APK on GitHub's Linux machine (`android-ci.sh`, started by `.github/workflows/android.yml`; A0, 2026-11-14), Hunspell for Android (`android-hunspell.sh`), the start check on an emulated tablet (`android-emulator.sh`), and the package's own files (`package/`: the manifest and the launcher icons). |
| `server/` | The sync server for Live Sync over the internet (1.0): `install-relay.sh` sets up n0's iroh-relay on a Debian or Ubuntu server of one's own, and its README says what it does; each release carries both with the license as `Quillbinder-<version>-Linux-Sync-Server.tar.gz` (`tools/sync-server-archive.sh`). Its test: `tests/server/`. |

Beside them: the key that signs the packages (`quillbinder-signing-public.pem`, here), and in `tools/` the package maker
(`make-package.py`), the release text (`release-notes.py`) and the download page (`download-page.py`).
