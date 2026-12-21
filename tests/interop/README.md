# Windows 11 and Linux project check

This kit contains synthetic writing only. It has no installer. Use a disposable local folder outside cloud sync and your writing folders. Use standard accounts, with a fresh application profile on each machine. No remote access, admin password, shared credentials or public runners are needed.

Use the Linux 0.109.1 RC10 desktop build and the Windows 0.109.0 RC10 test build identified by the run. Record their actual versions. If a matching build or a graphical desktop is unavailable, mark the relevant test as pending. Do not substitute a different build without recording it.

## File exchange, offline

1. Extract the entire archive. The Linux folder holds the original. The Windows folder holds a copy saved by the Windows core in CI. Keep the originals and always work on copies. Open the project inside the .quillbinder folder. Keep the folder intact when moving it.
2. On Linux, open the copy from Windows. Check Draft order (Arrival, Abfahrt), synopsis "Round trip A", bold Lighthouse, "Grüße aus Köln", "日本語 — Ελληνικά", and Reference 43 in the Research note. Arrival must end in "Windows 44.".
3. Add a new paragraph "Linux 45." to Arrival, save and close Quillbinder. Transfer the whole closed project folder to an empty folder on Windows using removable storage or a private file transfer.
4. Open on Windows, repeat the checks including both edits, and append "Windows 46.". Save and close. Transfer the whole folder back to another empty directory on Linux. Reopen there and check all three edits and formatting. Never open a shared copy simultaneously.

## Optional two-device Live Sync on a trusted private LAN

Use a fresh copy from Linux, separate from the file test. Only proceed on a private network you control. A hosted Linux container may lack a graphical session or LAN access. In that case skip this section. Leave the firewall in place and do not forward ports.

1. Open only the Linux copy on Linux. On both devices use File → Options → Live Sync, then Pair a Device. Compare the displayed codes in person. Confirm Codes Match on each device only when the codes match.
2. On Linux choose Share This Project and grant the Windows device Editor access in Hosted Projects. On Windows choose Join a Project and select Harbor Test. Do not open a second local copy.
3. Add "LAN 47." on Linux in Arrival. Wait until it appears on Windows. Add "LAN 48." on Windows in Abfahrt and check it on Linux. Save, close and reopen. Check both edits persist.
4. Remove project access on the host. Check that the other device cannot rejoin. Stop sharing the test project and remove the test pairing. Leave internet testing for a separate session.

Return only the fields in REPORT.txt. For failures include the step and a brief sanitized symptom. Do not send project files, codes, device names, network addresses, account names, full paths, screenshots, logs or credentials.

## Frozen desktop return fixture

The four files in `returned/Harbor Test.quillbinder` came from the Linux 0.109.1 RC10 desktop after appending “Linux 45.” to the output of Windows run 50518957007. All four input hashes matched the independent exchange manifest from run 50570283489. Only the index and three documents travel through the automated probe. Device settings, backup copies and local paths are excluded.

The Windows job runs `qb_roundtrip tests/interop/returned kit/Final final` to verify both earlier edits and save and reopen “Windows 46.”. Use an empty folder for each run. Reopen Final on Linux and verify step 4 above. The probe checks the document contents, order, formatting and synopsis. It does not certify writing-history counters, the installed Windows UI or peer synchronization.
