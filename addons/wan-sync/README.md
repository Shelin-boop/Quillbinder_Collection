# The part "Live Sync over the Internet" (`wan-sync`, 1.0, item 164)

`libqbwan` (`engines/qbwan`, Rust over iroh 1.x; interface `src/tools/QbWan.h`), built by `tools/build-qbwan.sh linux`
into `build/qbwan`. A part of the program on Linux only (`packaging/builtin-addons.txt`): the AppImage's program update
adds no library to the program itself (the runtime rule), so the library travels as a package. Windows has `qbwan.dll`
beside the program, Android `libqbwan.so` inside the APK; neither builds this package.

The program opens `engine/lib/libqbwan.so` with QLibrary only while WAN sync is switched on (`core/WanEngine.h`); there
is no link-time dependency. `stage.sh` leaves the package out with a message while the library is not built.
`tools/check-engine-package.py` checks a finished package: the library, RUNPATH `$ORIGIN`, nothing needed outside glibc and
libgcc_s, the license list of its crates (`engine/licenses/THIRD-PARTY-qbwan.txt`, made by cargo-about).
