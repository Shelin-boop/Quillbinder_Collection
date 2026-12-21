# RC10 checks on separate devices

Use disposable standard accounts and synthetic material. Keep every original intact. Record the Windows run, commit, full installer SHA-256 and exact Linux build. Verify the installer digest before running it. Use private test machines. Never share credentials, key material, screenshots, manifests containing paths, audio samples, or project settings. Record each result separately as PASS, FAIL or PENDING. Include only a short sanitized symptom and the step number for any failure. A development run provides evidence for that build only.

## Running the Windows playback kit

Use the separate windows-device-playback-test artifact from a successful device-audio run of the Windows integration branch. Match revision.txt to the run commit before use. Extract to a new local directory, outside any installation and project folders. Use an isolated standard Windows test account with a working output device. Turn the speakers down before starting. Do not install the test packages in an author profile.

Run `powershell.exe -NoProfile -File .\windows-playback.ps1` from the extracted folder. The launcher checks the file hashes, uses a fresh temporary data directory and reports only revision, exit status and counts. Allow up to 15 minutes. Keep temporary test output private. Any skipped assertion, nonzero exit or missing sound output leaves playback unverified. A hosted smoke run never counts as physical device evidence.

The suite checks that both decoding options are listed and exercises FFmpeg. Record its counts separately from listening observations. In the installed test application choose each available decoder under File > Options > Behaviors > Playback, restart after changing it and confirm which decoder actually started. Use the included tone.mp3, tone.ogg, red.mp4, green.mkv and blue.webm samples. Record unsupported formats and any fallback separately. Do not credit a fallback as a successful test of the requested decoder.

| Check | Result | Evidence to record without private data |
| --- | --- | --- |
| Automated m11 | PENDING | Revision, exit code, pass and skip counts |
| Windows decoder | PENDING | Active decoder, sample, audible output and controls |
| FFmpeg decoder | PENDING | Active decoder, sample, audible output and controls |
| Read Aloud | PENDING | Voice family, transport, volume and clipping observations |

## Audio and media

1. On a Windows desktop with a working output device, run the matching m11 suite with its media packages, sample files and both backends. Record the PASS, FAIL and SKIP counts for each backend. Require a clean exit and final zero-failure line. A machine without audio cannot verify the 18 skipped assertions.
2. In the installed application, play a synthetic interview, pause, seek, skip in both directions, insert a timestamp and resume from a saved position. Check the audio against the displayed position. Repeat with video. Exercise both available decoding options.
3. Read a synthetic passage aloud using a real installed voice. Change the volume during playback, pause and resume, stop, change the text and restart. Check for clipping, stale speech or unexpected volume changes. Record the model identifier and results separately from m11.

## Encryption in the installed application

1. In a new profile generate disposable writer and recovery keys. Export both to private, separate test folders. Keep these out of the evidence. Save a synthetic manuscript and make a backup before enabling encryption. Retain the original document bytes and a list of the archive entries with their uncompressed checksums.
2. Enable project and backup encryption. Save, back up, close, reopen and compare the text and formatting. Retain the encrypted document and backup outside the working copy. Verify that only the expected encrypted artifacts are present in the destinations.
3. With an independent GnuPG installation use separate, empty test keyrings for writer and recovery. Each must contain only its own secret key. For each, decrypt both the manuscript and the .zip.gpg backup. Compare the decrypted manuscript byte for byte and the extracted documents and media against the originals. Account for changing project metadata separately. Record four outcomes. Never paste passwords into command lines or logs.
4. In fresh sessions without cached credentials, check an incorrect passphrase, an unrelated key and a damaged copy. Each must fail without overwriting the valid originals. Verify the reverse direction using a supported GnuPG key and payload. Restore the verified backup into a new directory and reopen it.

## Interoperability and usability

1. Follow [the project exchange and paired-device procedure](README.md) using complete closed project copies. Compare the writing history before and after the first edit on a second device on the same calendar day. Record any counter reset even if all text survives.
2. Test S-F11 and S-F13 on two isolated computers, including takeover and reconnection. S-F12 requires a coordinated authorized internet peer. S-F14 needs a real voice and the network components running together. Do not expose a test agent to the public internet.
3. Have authors independently complete the functional inventory in FUNCTIONAL_ACCEPTANCE.md in English and German. Record the function, UI language, whether it was found without help, wording, keyboard focus, accessible labels, result and recovery after cancellation or error. Include offline operation with AI disabled. Flag every missing observation as pending.
