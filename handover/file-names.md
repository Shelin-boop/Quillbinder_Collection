kind: changed
areas: interface, other
files: tools/file_names.py, tools/update-feed.py, tools/download-page.py, tools/release-notes.py, tools/release-handover.py, tools/sync-server-archive.sh, tools/get-wan-lib.sh, packaging/linux/build-full-appimage.sh, translation-server/packaging/build-appimage.sh, nas-server/packaging/build-image.sh, nas-server/packaging/check-image.sh, nas-server/packaging/publish-image.sh, packaging/server/README.md
suites: v0116u, verlines, syncserver, v060, v0920, v0930e, v0940b, v1100t
state: finished

The files of a release are named Quillbinder, the version, the system and, for a server, what it is, on every system, without the word of the release. The address in the update file leads to the new names, and its name for the Windows setup program stays the one that earlier versions accept, so that they find the update.
