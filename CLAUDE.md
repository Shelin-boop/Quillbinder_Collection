# Quillbinder Windows development

**Binding product mandate:** [PROJECT.md](PROJECT.md). Linux Quillbinder is the master. Matching MAJOR.MINOR versions require complete functional, look-and-feel and interoperability parity; Windows PATCH versions are independent. Read the mandate before planning or changing functionality.

- Quillbinder supports authors in creating their own stories; it does not write stories for them. AI is optional assistance only. The core studio must remain usable completely offline and without AI; AI-dependent functions may be unavailable when AI is disabled.
- This repository is Windows-only. Do not modify, push to, run CI in, or coordinate jobs with Quillbinder_Collection or Linux/Android repositories unless the owner explicitly requests it.
- Use [FUNCTIONAL_ACCEPTANCE.md](FUNCTIONAL_ACCEPTANCE.md) as the owner's functional inventory and initial RC9 gap review. Reconcile it against the pinned Linux master, record evidence, and resolve applicable gaps before compatibility approval. Do not treat unchecked items as passed or Android-only items as Windows work.
- The current request is authoritative. Do not revive historical requirements or routine cross-platform build/test gates. The compatibility acceptance requirements in PROJECT.md remain mandatory. Keep changes small, readable and scoped to the request.
- Preserve project formats, data integrity, encryption, safe saving, recovery and signed-package verification. Do not reduce protection to make a build pass. Preserve the Linux baseline's shared interface contracts; do not make a unilateral breaking change.
- Test affected code on Windows first. Run focused regression checks for changes, including data loss or security regressions when relevant. Do not trigger full builds, full system tests, public releases, signing or external publication without explicit request.
- Use a single full Windows installer as the release goal; do not remove functioning add-ons or change delivery behavior until verified. Never commit secrets, signing private keys, credentials, manuscript files or build artifacts.
- Treat inherited code and tests as implementation/reference, not a backlog. Record concrete failures and avoid unrelated refactors. Do not claim tests passed unless run.
