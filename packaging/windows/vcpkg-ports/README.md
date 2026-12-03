# Overlay ports for the Windows build

vcpkg ports of the project's own that replace vcpkg's port of the same name (`--overlay-ports`), read by
`packaging/windows/win-vcpkg.sh`, `win-deps-pack.sh` (the Hunspell pack's recipe) and the workflows that run vcpkg.

- `hunspell/` (Windows 0.100.0): Hunspell 1.7.6 with its own CMake build; vcpkg's port was at 1.7.5.
