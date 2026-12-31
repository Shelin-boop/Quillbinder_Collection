# Third-party parts

Quillbinder's own source code and files are under the GNU General Public License, version 3 or (at your option)
any later version (GPL-3.0-or-later; `LICENSE`), since 0.100.0: anyone may use, copy, change and pass them on, as long
as copies and changes stay under the same license and come with their source code. The `NOTICE` file names the
project and its source. Versions from 0.80.0 to 0.99.x were published under the Apache License 2.0 and versions up
to 0.70.0 under the Zero-Clause BSD license (0BSD); copies of those versions stay under that license.

The program uses, and its AppImage carries, parts of other projects under their own licenses. None
of them is changed by the GNU General Public License of Quillbinder. The full license texts of everything the
AppImage carries are in `resources/licenses` (made by `tools/collect-licenses.py` from the Ubuntu
24.04 packages the libraries come from), in the AppImage under `usr/share/doc/quillbinder/licenses`,
and in the program under **Help > Third-Party Licenses** (also a button of **Help > About**).

| Part | Where | License |
|------|-------|---------|
| Qt 6.12.1 (Core, Gui, Widgets, Network, PrintSupport, Svg, Xml, DBus, Wayland and XCB platform parts, image format plugins; The Qt Company's own build for Linux, since 0.80.0; 6.12.0 before 0.93.0), with the parts Qt builds in (Qt's attribution files) and ICU 73.2 as Qt ships it | linked dynamically; carried by the AppImage | LGPL-3.0 (also available under GPL-2.0 / GPL-3.0); the parts inside Qt under their own licenses (MIT, BSD, Zlib, FTL, Unicode and others), ICU Unicode-3.0 |
| Qt PDF 6.140.0 (Pdf, PdfWidgets and its image plugin; since Qt 6.12 a Qt Extensions release of Qt WebEngine and Qt PDF with a version of its own, The Qt Company's build for Qt 6.12) | linked dynamically; carried by the AppImage | LGPL-3.0 (also available under GPL-2.0 / GPL-3.0); the parts inside it (PDFium and the parts of Chromium it uses) under their own licenses (BSD, Apache-2.0, FTL, Unicode, MIT and others) |
| Qt Multimedia 6.12.1 with Qt Quick, Qt QML, Qt OpenGL and Qt Concurrent (what its FFmpeg backend needs), Qt's TLS plugin | the add-ons "Media Playback", "Speech Transcription" and "Web Page Import" | LGPL-3.0 |
| Hunspell (spell checking) | linked dynamically; carried by the AppImage | tri-license MPL-1.1 / GPL-2.0-or-later / LGPL-2.1-or-later |
| The other libraries the AppImage carries (Hunspell's and the system parts linuxdeploy takes from Ubuntu 24.04: libxkbcommon, Wayland and XCB libraries and others) | carried by the AppImage | their own licenses (MIT, BSD, Zlib, LGPL and others); each with its Ubuntu copyright file in `resources/licenses` |
| AppImage type2-runtime (the start code of the AppImage file), with musl libc, libfuse, squashfuse, zstd and zlib linked into it | the beginning of the AppImage file | MIT; musl MIT, libfuse LGPL-2.1, squashfuse BSD-2-Clause, zstd BSD-3-Clause or GPL-2.0, zlib Zlib (`packaging/linux/licenses`) |
| Breeze icons (a subset; the microphone, record and list icons added in 0.61) | `resources/icons/` | LGPL-3.0-or-later, see `resources/icons/COPYING-BREEZE` |
| Monocypher 4.0.3 (only its Ed25519 check of package signatures, 0.65.0; unchanged) | `src/core/third_party/monocypher/`, compiled into the program | BSD-2-Clause (dual-licensed BSD-2-Clause or CC0-1.0), see `src/core/third_party/monocypher/LICENCE.md` |
| QtKeychain 0.18.0 | the program: keeps the passwords of the built-in encryption in the system's key store | BSD-3-Clause (`packaging/linux/licenses/qtkeychain.txt`) |
| FFmpeg 9.1 (decoding only, built without GPL parts; 9.0.2 before 0.93.0, 6.1.1 before 0.80.0) | the add-ons "Media Playback" (free formats only) and "Extra Video and Audio Formats" (every decoder; `addons/media-*`, built by `tools/build-ffmpeg.sh`) | LGPL-2.1-or-later; the add-ons carry their license texts |
| whisper.cpp and ggml (speech recognition), built by `tools/get-whisper.sh` | the add-on "Speech Transcription" | MIT (`speech/licenses/whisper.cpp-MIT.txt` in the add-on) |
| ONNX Runtime 1.32.0 (Microsoft's prebuilt library from the JAR and the headers from the AAR on Maven Central, checked by their SHA-256; `tools/get-onnxruntime.sh`, the pack `onnxruntime`; 0.99.0) | an engine package of the AI add-ons; the program loads it at run time (`dlopen`), it is not linked | MIT (the license files of the JAR and AAR, or the MIT text named by the POM, in the pack) |
| ggml 1.1.1, whisper.cpp 1.9.6, llama.cpp b12808 (libllama only), qwentts.cpp (commit 2edb35f) and Sonic (commit b93885d), built together by `tools/get-ai-engine.sh` (the pack `aiengine`; 0.99.0); ggml.h differs from the tag in one line (the length of a tensor's name, 128) | the engine packages of the AI add-ons (speech recognition, speech synthesis, changing the speed of speech, the Translation Helper's Hy-MT3 7B); shared libraries, loaded at run time | MIT (ggml, whisper.cpp, llama.cpp, qwentts.cpp); Sonic Apache-2.0; the pack carries the license texts. libqbai holds miniaudio (public domain or MIT-0), the CPU modules llamafile's sgemm (MIT): their texts are in the package "AI Engine" (`addons/ai-engine`, 0.99.0) |
| Botan 3.14.1 (a minimized build with the modules RNP needs; static, 0.99.0), RNP 0.18.1 (with the fix of CVE-2026-144690 from RNP's own source and a small change of our own: `tools/crypto-patches`) with its S-expression library sexpp, json-c 0.19 and bzip2 1.0.8 | the encryption built into the program: linked statically (`tools/get-crypto.sh`, the pack `crypto`); RNP uses the system's zlib, which the program already uses | Botan BSD-2-Clause; RNP BSD-2-Clause, BSD-3-Clause, Apache-2.0 and MIT parts, with the OCB license text of its source; sexpp MIT; json-c MIT; bzip2 its BSD-style license (`packaging/linux/licenses/crypto-*.txt`) |
| QtKeychain 0.18.0 (its Linux, Windows and Android backends; one change: libsecret.cpp takes three GLib functions from the libsecret it loads at run time) | `src/third_party/qtkeychain/`, compiled into the program: keeps the passphrase of the built-in encryption in the system's key store (KWallet or the Secret Service, whose libsecret is loaded at run time when present; Windows Credential Manager; Android Keystore) | BSD-3-Clause (`src/third_party/qtkeychain/COPYING`, `packaging/linux/licenses/qtkeychain.txt`) |
| The EFF's large word list (7,776 English words, Electronic Frontier Foundation, 2016; unchanged) | `src/core/crypto/words/`, inside the program: the passphrases of six words that the encryption suggests | CC-BY-3.0 (`src/core/crypto/words/LICENSE.txt`, `README.txt`) |
| ZXing-C++ 3.1.1 (the QR code: written on every system, read from the tablet's camera; the release's `core` folder without zint and its LICENSE, unchanged; only the QR code, the readers and the old writer are built; 1.0, item 164) | `src/third_party/zxing-cpp/`, compiled into the program (static, C++20 for its own files): the QR code of Live Sync's invitations | Apache-2.0; its part libzueci BSD-3-Clause (`packaging/linux/licenses/zxing-cpp.txt`) |
| ONNX Runtime 1.32.0 (Microsoft's prebuilt Linux x64 archive, checked by its SHA-256; `tools/get-onnxruntime.sh`, the pack `onnxruntime`; 0.99.0) | an engine package of the AI add-ons; the program loads it at run time (`dlopen`), it is not linked | MIT (license text and third-party notices of the archive in the pack) |
| ggml 1.1.1, whisper.cpp 1.9.6, llama.cpp b12808 (libllama only), qwentts.cpp (commit 2edb35f) and Sonic (commit b93885d), built together by `tools/get-ai-engine.sh` (the pack `aiengine`; 0.99.0); ggml.h differs from the tag in one line (the length of a tensor's name, 128) | the engine packages of the AI add-ons (speech recognition, speech synthesis, changing the speed of speech, the Translation Helper's Hy-MT3 7B); shared libraries, loaded at run time | MIT (ggml, whisper.cpp, llama.cpp, qwentts.cpp); Sonic Apache-2.0; the pack carries the license texts |
| ptts 0.8.4 and xn (Gradium: the model code of Phonon and Pocket TTS) and the Rust crates they are built from (about 120, at the versions pinned by `engines/qbvoice/Cargo.lock`; the library is built by `tools/build-qbvoice.sh`; 0.102.0, item 199) | `libqbvoice` (Quillbinder's engine of Read Aloud's small voices, `engines/qbvoice`, GPL-3.0-or-later), linked into it statically: the engine package "Small Voices Engine" (`voice-engine`), downloaded with the first small voice; not part of the program | MIT, Apache-2.0, BSD-2-Clause, BSD-3-Clause, ISC, Zlib or Unicode-3.0 (each crate's own; `engines/qbvoice/about.toml` lists the licenses allowed and the build stops at any other); every crate with its license text is in the package's `engine/licenses/THIRD-PARTY-qbvoice.txt` |
| Parts of pocket-tts 4.0.1 (Kyutai): the split of a text into pieces, the reading of the voices and the generation loop of its Rust program, adapted | `engines/qbvoice/src/text.rs`, `pocket.rs`, `tensors.rs`: compiled into `libqbvoice` | MIT (`engines/qbvoice/LICENSE-pocket-tts.txt`) |
| Pocket TTS (Kyutai; the English and German models without voice cloning) with voices made from the VCTK corpus (University of Edinburgh), from LibriVox readers (Voice-Zero) and from Kyutai's own recordings | not carried: downloaded by the program from Hugging Face when the writer chooses it (Read Aloud) | CC-BY-4.0 (the models, the VCTK voices); CC0-1.0 (the other voices) |
| Phonon 31m, English, and six of its voices (Gradium) | not carried: downloaded by the program from Hugging Face when the writer chooses it (Read Aloud) | Apache-2.0 |
| iroh 1.6.0 (n0, the connection library: QUIC with hole punching through a relay) and the Rust crates it is built from (about 300, at the versions pinned by `engines/qbwan/Cargo.lock`; the library is built by `tools/build-qbwan.sh`; 1.0, item 164) | `libqbwan` (Quillbinder's WAN library, `engines/qbwan`, GPL-3.0-or-later), linked into it statically: on Linux the part "Live Sync over the Internet" (`wan-sync`), on Windows `qbwan.dll` beside the program, on Android inside the APK; loaded only while WAN sync is switched on | MIT, Apache-2.0, ISC, BSD-2-Clause, BSD-3-Clause, Zlib, Unicode-3.0 or CDLA-Permissive-2.0 (each crate's own; MPL-2.0 is allowed as well; `engines/qbwan/about.toml` lists the licenses allowed and the build stops at any other). cargo-about writes every crate with its license and the license texts into `THIRD-PARTY-qbwan.txt`: the part's `engine/licenses`, `licenses\` beside `qbwan.dll`, the APK's `assets/licenses`. The source of each crate is the one crates.io publishes at the pinned version |
| Whisper models (converted for whisper.cpp) | not carried: downloaded by the program when the writer chooses one (Speech Transcription) | MIT |
| Test recording of the speech add-on (J. F. Kennedy, inaugural address, 1961; as whisper.cpp ships it) | the add-on "Speech Transcription" | public domain (a work of the United States government) |
| Name lists of the Name Generator | the add-on "Name Generator", made from the Python package Faker by `tools/make-name-lists.py` | MIT (`names/LICENSE-Faker.txt` in the add-on) |
| linuxdeploy, linuxdeploy-plugin-qt, appimagetool | used to build the AppImage, not part of the program | MIT |

**The container image of Quillbinder Server** (`nas-server/`, since 0.111.0) holds:

| Part | Where in the image | License |
|------|-------|---------|
| Quillbinder Server, with the parts compiled into it (RNP, Botan, json-c, bzip2, Monocypher, QtKeychain, ZXing-C++, the EFF's word list; see above) | `/opt/quillbinder-server/bin` | GPL-3.0-or-later; the parts under their own licenses |
| Qt 6.12.1 (Core, Gui, Network, Xml, DBus, the "offscreen" platform part and the TLS part for OpenSSL; The Qt Company's own build) and its ICU 73.2 | `/opt/quillbinder-server/lib` and `plugins` | LGPL-3.0; ICU Unicode-3.0 |
| Ubuntu 24.04: Canonical's base image with the packages the server needs (glibc, the GCC runtime, OpenSSL 3, GLib, D-Bus, fontconfig, FreeType, the DejaVu fonts, Kerberos, Brotli, X11 and XCB libraries, libxkbcommon, GLVND, tzdata, since 0.112.0 `smbclient` of Samba, which reads the key file of encrypted projects as a program of its own, and what they depend on) | the rest of the image | their own licenses (GPL, LGPL, MIT, BSD, Apache-2.0 and others) |

The license texts are in the image: those of the server and of Qt in `/opt/quillbinder-server/licenses`, that of each Ubuntu package in
`/usr/share/doc/<package>/copyright`. `/usr/share/doc/quillbinder-server/ubuntu-packages.txt` names each Ubuntu source package with its version;
its source is in Ubuntu's archive (`apt-get source <package>=<version>`, and all versions at launchpad.net).

The source code of every one of these parts, exactly in the version the AppImage and the add-ons
carry, is in the release "Third-party source code" of the project page:
https://github.com/Shelin-boop/Quillbinder_Collection/releases/tag/third-party-sources (the Qt Project's
source release of Qt 6.12.1 and, since 0.93.1, the one of Qt WebEngine and Qt PDF 6.140.0 (Qt PDF's source, which
Qt's own source release no longer holds since Qt 6.12), one file per Ubuntu source package, FFmpeg with the patch and build scripts of
the add-ons, the AppImage runtime with the libraries it links in; `tools/collect-sources.py` makes them, the
release workflow publishes them). Help > Third-Party Licenses names the file for each library; Ubuntu's archive has the Ubuntu
packages as well (`apt-get source <package>=<version>`). The libraries inside the AppImage may be
replaced with other builds of the same version (extract the AppImage with `--appimage-extract`).

Scrivener and Scapple are names of products of Literature & Latte. Quillbinder is an independent
program, not made by or connected with Literature & Latte. It reads and writes their file formats so
that projects can move between the programs; it contains no program code of them.
