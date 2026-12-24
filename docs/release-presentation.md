# Author-facing release and download pages

The audience is authors, not developers. The website and GitHub release must make the full Windows installer the first and most prominent action. No build matrices, internal test files, alternate stripped-down packages, developer setup instructions or source ZIP/TAR links as competing download choices. GitHub automatically generates source archives; leave them unobtrusive in the assets area.

## Prepared files
- docs/index.html and docs/de/index.html: responsive English/German download pages with accessible typography, light/dark modes and no scripts or tracking.
- docs/release-notes-template.md: bilingual release body with the full-installer link first and the same readable feature overview.
- Feature list is derived from the owner-provided functional inventory, including RC9 planned functions, integrated into one overview rather than a roadmap. Android-only features are excluded; the English/German UI restriction is reflected.

## Publication gate for each release

Before publication reconcile every feature claim against the pinned Linux reference and FUNCTIONAL_ACCEPTANCE.md, and verify in the actual Windows installer. Remove or correct unsupported claims in both languages and both surfaces; do not claim compatibility if a master function is missing. In particular the Story Arc Analyzer, search navigation, full-file updater, EN/DE localization, optional AI capabilities and all interoperability requirements are unverified until acceptance. Do not copy the target overview into a live release without review.

For an approved release:
1. Publish one full Windows x64 setup.exe and the required signed checksum assets; retain required legal/source access separately. No partial installers or test binaries on the public release page. One exception since 0.110.0, by the owner's wish of 2026-12-24: Quillbinder Translation Server is a program of its own and has its own setup.exe and signed checksum beside the full installer, named below it as an optional download (tools/windows-release-draft.py --server).
2. Use exact versioned asset URLs for the large download link in both HTML pages and the release body. Replace VERSION, FULL_INSTALLER_URL, INSTALLER_SIZE, CHECKSUM_URL in the release template. Use actual version/size/system requirements and verified installation steps. Retain a smaller checksum link and source/help links below the primary action.
3. Replace the disabled status block and preview notice in both HTML pages with the actual approved version/date and prominent active link. Keep a single coherent feature overview, not a current/future split. Add a Windows screenshot if available and verified.
4. Verify actual links, download name and bytes, checksum, accessibility and desktop/mobile layout; confirm both languages show equivalent content. No false "latest" claims or links to a missing asset.
5. Serve the static pages via GitHub Pages from main /docs (owner must enable this in Settings > Pages if not enabled; connector cannot change Pages settings). Once verified live, link the published site prominently from README and GitHub release. If no approved release exists, keep the download unavailable.

The download pages are source files only until Pages is enabled. No release or site has been published by this preparation. Existing prior Linux/Collection releases are not presented as an approved independent Windows version.

## Verified source-level distinctions (2026-12-17)

- External synced folders: `src/core/SyncSafety.h` and manual section on synced folders describe lock hints and preserving conflicting versions; external software transfers files. Do not promise conflict-free simultaneous editing via a cloud folder.
- Built-in Live Sync: `src/core/collab/Service.h`, `ClientSession.h`, `ProjectHostBackend.h` and `net/IrohLink.cpp` implement a host/replica system and reject relayed project-data paths. LAN and WAN are distinct; WAN uses a discovery/connection server and requires a direct peer connection. Do not conflate this with external folder synchronization.
- Encryption: `src/core/crypto/OpenPgp.h`, `OpenPgp.cpp` and `ProjectCrypto.h` specify RNP/Botan OpenPGP v4 Curve25519 keys, AES-256 SEIPD v1/MDC, individual project files and .zip.gpg backups with writer/recovery recipients. Compatible tools can decrypt with the proper private key and passphrase. Avoid claiming all historical or arbitrary GPG implementations support these keys. `tests/v0990e_tests.cpp` contains two-way GnuPG tests that can skip when gpg is absent; real candidate decryption must be demonstrated before publication. No Windows runtime result is asserted here.

Owner privacy is a publication gate: follow [OWNER_PRIVACY.md](../OWNER_PRIVACY.md). Use neutral project attribution and repository contact links; no personal names, email addresses or other private owner information in public copy or installer metadata. The fictional Shelin profile/theme is permitted.

## Offline Windows release draft

After win-release.sh and feed generation, run the following in Git Bash with the actual stage output, feed path and intended tag. Keep the draft outside the files directory.

```bash
python -I tools/windows-release-draft.py "$OUT" "$FEED" "$TAG" > release-draft.md
```

The draft uses the full-setup.sha256 asset name produced by win-release.sh. It compares the local installer bytes against the checksum and the Windows feed and fills both installer links. The internal warning stays in place pending review. Check the signature, approved asset names, hosting and live download separately. The command neither signs nor publishes anything.
