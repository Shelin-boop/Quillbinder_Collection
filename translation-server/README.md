# Quillbinder Translation Server (Windows)

A small program of its own beside Quillbinder: it translates for the writer's other devices with a model on this computer's graphics
card. What it does for the writer: `docs/manual.md`, section 10, "Your own translation server". It is built, tested and packed apart from
Quillbinder and is in no package of it.

## What it shares

`src/core/collab/net` (TLS 1.3 and the pairing of Live Sync, with a key, a folder and a service name of its own), `src/core/translation`
(the wire format; the device's side is there too and belongs to Quillbinder), `engines/qbai` (the AI engine), the Translation Helper's
`ModelStore` and `catalog.json` (the models and their download).

## The same as in the Linux line, and what differs

The Linux line (branch `main`, `translation-server/`) is the master. Taken over unchanged: `ServerCore` (but for the names of virtual
networks in `addresses()`), `Worker.h`, `AllowDialog`, `Status`, `ServerKeys`. Windows has its own:

- `Firewall`: reads Windows Firewall's own rules (`INetFwPolicy2`; no text in the system's language) and judges them as Windows does: a rule
  that blocks wins. Windows makes such a rule when somebody says no to its own question at a program's first start, so the command that
  opens the port takes every rule for this program out first. It runs `netsh.exe` through Windows' question (`runas`), for this program
  only, one TCP port and UDP 5353, for every kind of network (Windows counts a new home network as a public one) and from private
  addresses only.
- `Autostart`: the user's `Run` entry in the registry; an entry that is switched off in Windows' settings counts as off.
- `EngineWorker`: `qbai.dll` with its own folder (`engine\` beside the program; `core/WinDll.h`).
- `main.cpp`: `--quit`, `--open-firewall`, `--close-firewall`, `--remove-settings` for the setup program and the uninstaller.
  `--remove-settings` deletes by name only, because `--data` may name a folder with other things in it.
- `ServerWindow`: the firewall's texts.

## A new device

The device presses Connect, the server asks "Allow this device?" with its name and address (`AllowDialog`), and a yes pairs the two: from
then on each knows the other's key, and the device is let in from every private network without a question, also after it forgot the
server. Nobody compares digits (the writer, 2026-12-24), so nothing proves at that first moment that nobody sits between the two; that is why
the question says to allow only a device that is being connected just now. One question at a time, five in ten minutes, two minutes for an
answer. The server tells its addresses to every device; the device keeps them and tries them all (`src/core/translation/ServerLink`).

When a file that is the same changes in one line, change it in the other. `ServerCore` and `Worker.h` are also the counterpart of
Quillbinder's suite `v1100t`.

## Build, test, pack

`packaging/windows/win-translation-server.sh <results>` on a Windows machine, `.github/workflows/windows-translation-server.yml` on GitHub:
the tests (`tests/server_tests.cpp`), the program folder, the setup program (`packaging/windows/quillbinder-translation-server-setup.iss`),
and that one installed, updated over the running server and uninstalled. A release does all of it again, except the translation with the
real model (`release-windows.yml`, job "translation-server"): a failed test ends the release. The setup lies beside Quillbinder's with a
signed checksum of its own.
Texts: `lupdate -locations none -no-obsolete -source-language en -target-language de src -ts translations/server_de.ts`, then `lrelease`.
