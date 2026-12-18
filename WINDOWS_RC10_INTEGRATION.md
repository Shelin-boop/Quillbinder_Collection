# Windows RC10 verification

The owner selected the completed Linux v0.109.0-rc10 release at 3ec6b3813086114c890f142419c44af14f9137a4. Its build 50327575731 and release 50328170270 succeeded. The Linux system run 50311868492 used d406bf99 with the same file tree. The published handover digest is in PLANS.md. These observations identify the reference only.

Windows candidate 03563dc4fd168bc04d370fa3e0061346b907a6d7 has the same product and suite sources as focused run [50368712724](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50368712724). The Windows workflows changed for evidence collection. Only the candidate's own runs count toward final verification.

## Change checklist

Use the [existing function inventory](WINDOWS_RC9_COVERAGE.md) for unchanged functions. The following entries cover the handover delta and additional owner requests. Suite names identify verification targets. A pass establishes the tested assertions only.

| Area | Windows verification | Remaining boundary |
|---|---|---|
| Import cancellation, settings search, binder undo, progress while combining, active document, First Start, empty format bar, personal files on uninstall, backup copy identity and edited map notes | v0108b, v0940a and S-M02 | Review dialog placement under scaling and installed uninstall with user data |
| Unknown map elements, minimum reader version and round trips | v0108a | Exchange representative projects in both directions |
| Handwriting data, encrypted names, backups and recovery | v0102a checks NTFS permissions, v0990f, S-Z04/05/06 and W-G01 | Installed Gpg4win and peer recovery remain independent |
| Certificate expiry and revocation, release switches, feed generation | v0913, v0920, audit1 and offline Windows feed test | Production signing and publishing remain gated |
| HTML and Word 97 readers | fuzz and audit1 | Native Windows coverage differs from continuous Linux fuzzing |
| Detached Live Sync checks, file writers and network paths | ls3, ls4, wan2 and wan3 | Real peer, service and mixed-version verification remains open |
| EN/DE resources, extensible language registry, manuals and fallback | v0950f/g, v0990j/n | Manuscript text remains unrestricted. Review both interfaces manually |
| Owner additions beyond the pinned reference | v0108b and v0106a/b for retained search and navigation, v0990n for live volume and persistence, storyarc for graph controls and numbering | Human checks include playing real audio and viewing dense graphs at high DPI |
| Infrastructure | Windows setup and layout probes, native regression and system accounting | Linux AppImage, Linux distribution pages, server installation and Android workflows stay outside this branch. Their upstream results cannot validate Windows distribution |

## Runs

- [Regression](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50372295573) includes required and exploratory suites, both setup probes and independent recovery.
- [System and usability](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50372295570) includes 12 shards, the separate offline pass and reconciliation.
- See PLANS.md for status, findings and follow-up. No compatibility, public release, signing or merge approval is implied.

## v0100k

The Windows runner includes the Translation Helper 2.0 suite. It checks the plug-in registration, settings migration, model locking, licenses, privacy and documentation. Run it with the suite selector v0100k.
