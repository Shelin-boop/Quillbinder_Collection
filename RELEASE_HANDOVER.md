# Quillbinder 0.112.1 beta (Linux)

| | |
|---|---|
| Version | 0.112.1 beta |
| Release | tested |
| Tag | v0.112.1-beta |
| Source commit | a45ba3572d1bd90edf3494bf4d752dd486d9312c, 2026-12-29 12:28 UTC |
| Previous release | v0.112.0-beta, 932e2f51d1e28b195d48b825215dc33807006398 |
| Commits | 5 |

## 1 Functionality

### Added
None.

### Changed
- **download-page-docker-image** (verified): On the download page, the Docker image of the server for a NAS has a button of its own under "Servers", right above the sync server, with the steps to import it. Before, it was only a link at the end of the folded steps. Files: `tools/download-page.py`. Suites: syncserver, v1100t.
- **nas-every-allowed-device** (verified): On the server's page you tick every device that may work with your encrypted projects; each of them opens the lock "Your own devices" and reads the projects with its own key, and none has to stay on. Before, the locks knew one key only. Locks from 0.112.0 go on as they are until you change them, and devices with 0.112.0 work with the new server. Files: `nas-server/src/*`, `nas-server/resources/page.js`, `src/core/collab/Service.h`, `src/core/collab/Service.cpp`, `src/core/collab/Authority.h`, `src/core/collab/Authority.cpp`, `src/core/crypto/ProjectCrypto.h`, `src/core/crypto/ProjectCrypto.cpp`. Suites: v0112n, v0112t.

### Fixed
- **hand-over-can-be-tried-again** (verified): A hand-over of hosting that did not come about, for example because the other device was switched off just then, no longer makes the host refuse every later one. Transfer Hosting works again afterward, and a project goes back to the first device in the order by itself. Files: `src/core/collab/Handover.cpp`. Suites: ls6.
- **nas-finds-devices-after-restarts** (verified): The server keeps the last known address of a device that did not call between two starts. Before, it forgot it, and after the next start it did not ask that device for the lock. Files: `nas-server/src/NasServer.cpp`. Suites: v0112n.
- **removed-device-gives-project-back** (verified): A device that is removed on the server's page, or whose tick for the encrypted projects goes, while it still hosts a project in the first minute after a start of the server gives the project back first; the page says so. Before, it went on as the host for the other devices, without the server. Files: `nas-server/src/NasServer.h`, `nas-server/src/NasServer.cpp`, `nas-server/src/SetupPage.cpp`, `src/core/collab/Service.h`, `src/core/collab/Service.cpp`. Suites: v0111n, v0112n.

### Removed
None.

## 2 UI, behavior, file formats, interfaces, protocols

### UI
- **nas-every-allowed-device** (verified): On the server's page you tick every device that may work with your encrypted projects; each of them opens the lock "Your own devices" and reads the projects with its own key, and none has to stay on. Before, the locks knew one key only. Locks from 0.112.0 go on as they are until you change them, and devices with 0.112.0 work with the new server.
- **removed-device-gives-project-back** (verified): A device that is removed on the server's page, or whose tick for the encrypted projects goes, while it still hosts a project in the first minute after a start of the server gives the project back first; the page says so. Before, it went on as the host for the other devices, without the server.

### Behavior
- **hand-over-can-be-tried-again** (verified): A hand-over of hosting that did not come about, for example because the other device was switched off just then, no longer makes the host refuse every later one. Transfer Hosting works again afterward, and a project goes back to the first device in the order by itself.
- **nas-every-allowed-device** (verified): On the server's page you tick every device that may work with your encrypted projects; each of them opens the lock "Your own devices" and reads the projects with its own key, and none has to stay on. Before, the locks knew one key only. Locks from 0.112.0 go on as they are until you change them, and devices with 0.112.0 work with the new server.
- **nas-finds-devices-after-restarts** (verified): The server keeps the last known address of a device that did not call between two starts. Before, it forgot it, and after the next start it did not ask that device for the lock.
- **removed-device-gives-project-back** (verified): A device that is removed on the server's page, or whose tick for the encrypted projects goes, while it still hosts a project in the first minute after a start of the server gives the project back first; the page says so. Before, it went on as the host for the other devices, without the server.

### File formats
- **nas-every-allowed-device** (verified): On the server's page you tick every device that may work with your encrypted projects; each of them opens the lock "Your own devices" and reads the projects with its own key, and none has to stay on. Before, the locks knew one key only. Locks from 0.112.0 go on as they are until you change them, and devices with 0.112.0 work with the new server.

### Interfaces
None.

### Protocols
None.

## 3 Dependencies

None.

## 4 Test cases

- Added: none
- Changed: ls6, syncserver, v0111n, v0112g, v0112n, v0112t
- Removed: none
- Other test files changed: `tests/check-counts.txt`, `tests/nas_locks_fixture.h`

## 5 Test results


| Suite | Result | Note |
|---|---|---|
| addonentry | passed | 25 checks |
| audit1 | passed | 69 checks |
| deps | passed | 79 checks |
| fixes | passed | 35 checks |
| fuzz | passed | 15 checks |
| handover | passed | 47 checks |
| ls1 | passed | 172 checks |
| ls10 | passed | 193 checks |
| ls2 | passed | 90 checks |
| ls3 | passed | 139 checks |
| ls4 | passed | 290 checks |
| ls5 | passed | 289 checks |
| ls6 | passed | 229 checks |
| ls7 | passed | 230 checks |
| ls8 | passed | 151 checks |
| ls9 | passed | 113 checks |
| lsr | passed | 131 checks |
| lsroute | passed | 15 checks |
| lsx | passed | 50 checks |
| m10 | passed | 78 checks |
| m11 | passed | 82 checks |
| m12 | passed | 84 checks |
| m13 | passed | 53 checks |
| m14 | passed | 64 checks |
| m6 | passed | 53 checks |
| m7 | passed | 56 checks |
| m8 | passed | 48 checks |
| m9 | passed | 55 checks |
| mmfmt | passed | 47 checks |
| mmoverview | passed | 54 checks |
| models5 | passed | 174 checks |
| models6 | passed | 61 checks |
| models8 | passed | 13 checks |
| notesplain | passed | 22 checks |
| qb_tests | passed | 401 checks |
| relgate | passed | 84 checks |
| saveas | passed | 58 checks |
| secwatch | passed | 90 checks |
| sticky | passed | 90 checks |
| storyarc | passed | 53 checks |
| stshard | passed | 38 checks |
| syncserver | passed | 56 checks |
| translator | passed | 114 checks |
| ui | passed | 180 checks |
| v0100a | passed | 49 checks |
| v0100b | passed | 37 checks |
| v0100c | passed | 121 checks |
| v0100d | passed | 14 checks |
| v0100e | passed | 85 checks |
| v0100f | passed | 60 checks |
| v0100g | passed | 55 checks |
| v0100h | passed | 34 checks |
| v0100i | passed | 72 checks |
| v0100j | passed | 95 checks |
| v0100k | passed | 39 checks |
| v0100l | passed | 27 checks |
| v0100n | passed | 37 checks |
| v0100o | passed | 66 checks |
| v0100p | passed | 38 checks |
| v0100q | passed | 13 checks |
| v0100r | passed | 22 checks |
| v0100s | passed | 33 checks |
| v0100t | passed | 39 checks |
| v0100u | passed | 36 checks |
| v0100x | passed | 9 checks |
| v0102a | passed | 48 checks |
| v0103a | passed | 57 checks |
| v0104a | passed | 40 checks |
| v0105a | passed | 83 checks |
| v0105b | passed | 29 checks |
| v0106a | passed | 93 checks |
| v0106b | passed | 83 checks |
| v0106c | passed | 9 checks |
| v0106w | passed | 34 checks |
| v0108a | passed | 71 checks |
| v0108b | passed | 42 checks |
| v0109a | passed | 30 checks |
| v0109b | passed | 34 checks |
| v0111b | passed | 110 checks |
| v0111f | passed | 147 checks |
| v0111i | passed | 50 checks |
| v0111n | passed | 155 checks |
| v0111q | passed | 82 checks |
| v0111r | passed | 76 checks |
| v0112b | passed | 42 checks |
| v0112g | passed | 54 checks |
| v0112h | passed | 76 checks |
| v0112n | passed | 417 checks |
| v0112p | passed | 63 checks |
| v0112r | passed | 17 checks |
| v0112t | passed | 116 checks |
| v017 | passed | 131 checks |
| v018 | passed | 56 checks |
| v019 | passed | 61 checks |
| v020 | passed | 122 checks |
| v021 | passed | 109 checks |
| v0211 | passed | 90 checks |
| v0212 | passed | 104 checks |
| v040 | passed | 52 checks |
| v0401 | passed | 26 checks |
| v0402 | passed | 89 checks |
| v0403 | passed | 60 checks |
| v050 | passed | 46 checks |
| v060 | passed | 25 checks |
| v0601 | passed | 49 checks |
| v0602 | passed | 15 checks |
| v0603 | passed | 36 checks |
| v0604 | passed | 20 checks |
| v0605 | passed | 34 checks |
| v061 | passed | 69 checks |
| v0611 | passed | 49 checks |
| v062 | passed | 83 checks |
| v064 | passed | 99 checks |
| v0641 | passed | 27 checks |
| v0642 | passed | 47 checks |
| v0650 | passed | 59 checks |
| v0700 | passed | 63 checks |
| v0810 | passed | 43 checks |
| v0811 | passed | 22 checks |
| v0812 | passed | 56 checks |
| v0813 | passed | 99 checks |
| v0900 | passed | 101 checks |
| v0901 | passed | 84 checks |
| v0902 | passed | 62 checks |
| v0903 | passed | 39 checks |
| v0904 | passed | 12 checks |
| v0910 | passed | 41 checks |
| v0911 | passed | 48 checks |
| v0913 | passed | 32 checks |
| v0920 | passed | 106 checks |
| v0930 | passed | 72 checks |
| v0930b | passed | 36 checks |
| v0930c | passed | 19 checks |
| v0930d | passed | 90 checks |
| v0930e | passed | 38 checks |
| v0930f | passed | 50 checks |
| v0931 | passed | 30 checks |
| v0940a | passed | 38 checks |
| v0940b | passed | 87 checks |
| v0940c | passed | 49 checks |
| v0940d | passed | 100 checks |
| v0940e | passed | 90 checks |
| v0950a | passed | 24 checks |
| v0950b | passed | 43 checks |
| v0950c | passed | 129 checks |
| v0950d | passed | 76 checks |
| v0950f | passed | 39 checks |
| v0950g | passed | 33 checks |
| v0990b | passed | 73 checks |
| v0990c | passed | 33 checks |
| v0990d | passed | 82 checks |
| v0990e | passed | 106 checks |
| v0990f | passed | 238 checks |
| v0990g | passed | 61 checks |
| v0990h | passed | 117 checks |
| v0990j | passed | 161 checks |
| v0990k | passed | 82 checks |
| v0990l | passed | 215 checks |
| v0990m | passed | 39 checks |
| v0990n | passed | 131 checks |
| v0990o | passed | 63 checks |
| v1000a | passed | 43 checks |
| v1000b | passed | 49 checks |
| v1100a | passed | 39 checks |
| v1100t | passed | 215 checks |
| v1100z | passed | 46 checks |
| v1101l | passed | 203 checks |
| verlines | passed | 20 checks |
| w2 | passed | 21 checks |
| w3 | passed | 10 checks |
| w4c | passed | 5 checks |
| wan1 | passed | 32 checks |
| wan2 | passed | 60 checks |
| wan3 | passed | 83 checks |
| welcdark | passed | 6 checks |

## 6 Coverage gaps

- File without an entry: `CMakeLists.txt`
- File without an entry: `docs/i18n/de/manual.md`
- File without an entry: `docs/i18n/de/nas-guide.md`
- File without an entry: `docs/manual.md`
- File without an entry: `docs/nas-guide.md`
- File without an entry: `resources/welcome/docs/20-nas-server.md`
- File without an entry: `resources/welcome/i18n/de/docs/20-nas-server.md`
- File without an entry: `src/core/collab/Reseal.h`
- File without an entry: `src/core/collab/ServerLocks.h`

## 7 Known defects

None.

## 8 Changes without description

- `CMakeLists.txt` (changed): f4297fb9 System test S-E05: without MALLOC_PERTURB_, glibc wrote 57 MB at every growth of a text there [skip ci]
- `docs/i18n/de/manual.md` (changed): f4297fb9 System test S-E05: without MALLOC_PERTURB_, glibc wrote 57 MB at every growth of a text there [skip ci]
- `docs/i18n/de/nas-guide.md` (changed): f4297fb9 System test S-E05: without MALLOC_PERTURB_, glibc wrote 57 MB at every growth of a text there [skip ci]
- `docs/manual.md` (changed): f4297fb9 System test S-E05: without MALLOC_PERTURB_, glibc wrote 57 MB at every growth of a text there [skip ci]
- `docs/nas-guide.md` (changed): f4297fb9 System test S-E05: without MALLOC_PERTURB_, glibc wrote 57 MB at every growth of a text there [skip ci]
- `resources/welcome/docs/20-nas-server.md` (changed): f4297fb9 System test S-E05: without MALLOC_PERTURB_, glibc wrote 57 MB at every growth of a text there [skip ci]
- `resources/welcome/i18n/de/docs/20-nas-server.md` (changed): f4297fb9 System test S-E05: without MALLOC_PERTURB_, glibc wrote 57 MB at every growth of a text there [skip ci]
- `src/core/collab/Reseal.h` (changed): f4297fb9 System test S-E05: without MALLOC_PERTURB_, glibc wrote 57 MB at every growth of a text there [skip ci]
- `src/core/collab/ServerLocks.h` (changed): f4297fb9 System test S-E05: without MALLOC_PERTURB_, glibc wrote 57 MB at every growth of a text there [skip ci]
