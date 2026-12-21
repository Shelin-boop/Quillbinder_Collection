# Quillbinder Windows — project mandate

## Product purpose

Quillbinder is a writing studio for authors of long-form texts, particularly novels. Its purpose is to provide every tool that can meaningfully support authors in planning, organizing, writing, revising and completing their work, without writing the story for them. The author remains in control of the creative process. AI-assisted tools are permitted solely to support the author, not to take over authorship. Quillbinder must be capable of operating entirely offline and must remain usable without AI, even if AI-dependent functions are then unavailable.

Offline and AI-free operation are independent requirements: optional online services and optional AI must not be prerequisites for the core writing workflow. No mandatory account, online activation, remote AI service or network connection may be required to use the core studio. Authors must be able to disable network-dependent functions and use locally available resources. New supporting features follow the Linux master roadmap; this product purpose does not authorize unilateral Windows feature additions.

## 1. Product authority

Linux Quillbinder is the master version and functional reference. Windows is an independently developed Windows implementation of that product, not an independent product or feature roadmap. The Windows implementation follows the corresponding Linux version. Obtain the exact Linux reference revision read-only before starting a compatibility delivery; never infer its behavior from stale Windows documentation. Do not modify the master repository, trigger its workflows, or impose Windows development requirements on it.

## 2. Versioning

Use the same three-component scheme as Linux: `MAJOR.MINOR.PATCH` (main version, sub-version, bugfix).
- MAJOR and MINOR identify the Linux functional baseline. Matching MAJOR.MINOR versions must be fully functionally compatible regardless of PATCH.
- PATCH tracks Windows bug fixes independently; it must not introduce or remove functionality or break compatibility with that Linux functional baseline.
- Windows may lag behind Linux. Do not designate a Windows build as compatible with a new MAJOR.MINOR baseline until every required feature and interface has been implemented and verified. A development candidate may target that version, but is not a compatibility-approved release.
- Record the exact Linux reference version and commit in the Windows release evidence.

For example, Linux 0.108.3 and Windows 0.108.1 must provide the same functionality and interoperate. Different patch numbers are not a reason to omit a feature or accept an incompatible interface.

## 3. Mandatory parity

Every Windows release claiming the same MAJOR.MINOR as Linux must meet all of the following:

- **Functional parity:** Every user-facing function and option implemented in the Linux baseline is implemented and working on Windows, including optional AI, add-ons, imports/exports, security, saving, recovery and collaboration. No missing or reduced functionality, placeholders or silent fallbacks.
- **Look and feel:** Match menus, commands, labels, layouts, themes, icons, toolbars, interaction behavior and user workflows. Necessary native Windows adaptations (for example file dialogs and OS integration) must preserve the same capabilities and comparable experience; document material deviations and obtain owner approval before accepting them.
- **Interoperability:** All cross-version interfaces must work in both directions with identical functional capabilities and compatible semantics. This includes project files and metadata, interchange formats, encryption, shared data, Live Sync, protocol and API behavior, and extension interfaces wherever applicable. Native executable packages may differ by OS; their shared contracts and user-facing capabilities must not.
- **Data safety:** Preserve manuscripts, metadata, encryption and recovery across compatible versions. No silent loss, conversion damage or weakening of security.

No exception to functional or interface parity may be represented as full compatibility.

## 4. Development and release verification

[QUALITY_AND_TESTING.md](QUALITY_AND_TESTING.md) is binding for every Windows build. The shipped application interface and user-facing documentation support English and German only, with extensible localization architecture. Author text language capabilities remain subject to the Linux master. Finalize a new functional baseline only after the corresponding Linux revision is complete; independent preparation may proceed earlier.

The owner has delegated independent Windows repository development, build, test and CI decisions to the assistant. Keep Windows development, builds, dependencies, tests and releases independent. Linux is a read-only reference, not a mandatory build target. Do not rebuild or retest Linux or Android on each Windows change. Shared compatibility requirements do not imply shared code, CI or job locks.

For each new functional baseline, establish a concise feature and interface checklist against the pinned Linux reference. Verify every requirement on Windows using focused tests and existing Linux-produced reference artifacts where suitable. Verify cross-platform interoperability in both directions with representative compatible Linux artifacts or actual peers as necessary. Where evidence is missing, record the requirement as unverified, not passed. Reuse valid unchanged evidence for patch releases and test affected functionality and regressions.

A compatibility-approved Windows release requires evidence of complete parity, not merely a successful build or version number match. The owner's standing authorization covers Windows development and build/test work. Public release and signing must satisfy the acceptance and signing requirements; do not change another repository. If a necessary interoperability check cannot be performed independently, report that blocker and request authorization for that specific check rather than silently skipping it.

## 5. Scope

Prefer clean, modern, readable Windows code and the single full Windows installer. Windows implementation details may differ from Linux; the observable product must not. The master baseline defines the product, while the owner defines the current task. Historical notes are not an active backlog.

## Public release presentation

Follow [docs/release-presentation.md](docs/release-presentation.md). The public download page and release body must prioritize one prominent full Windows installer, provide a readable comprehensive author-facing function overview in English and German, and only advertise verified functionality. Developer materials must remain secondary.

## Owner privacy

[OWNER_PRIVACY.md](OWNER_PRIVACY.md) is binding. No private owner information may appear in public source, history, documentation, builds, metadata or releases. The fictional profile/theme name Shelin is the only permitted owner-related persona name in product content. Review imported changes before publishing and treat possible disclosure as a release blocker.
