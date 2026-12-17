#!/usr/bin/env bash
# Builds the Windows versions of the add-ons that carry libraries (port, W2, 2026-11-07).
# Runs in Git Bash on the Windows runner (packaging/windows/win-ci.sh) after the build.
#
#   packaging/windows/win-addons.sh <build dir> <Qt dir> <output dir>
#
# - Writing tools and importers (addons/*/plugins.txt, import-web): their DLLs from
#   <build>/tool-plugins (libqb-x.so in plugins.txt is qb-x.dll here).
# - Media Playback: qb-media.dll, qb-media-impl.dll, Qt Multimedia of the Qt the program was built
#   with, and Qt's Windows backend (the decoders of Windows, no FFmpeg; see
#   plugins/media/MediaEngineWin.cpp).
# - Extra Video and Audio Formats (W3): Qt's FFmpeg backend and the FFmpeg DLLs The Qt Company
#   builds for Qt Multimedia; refused when FFmpeg reports a GPL or non-free build.
# - Speech Transcription (W4c, 2026-11-12): qb-speech.dll, qb-speech-impl.dll, Qt Multimedia, whisper.cpp of
#   packaging/windows/win-whisper.sh (QB_WHISPER_DIR; the processor only).
# - Translation and Proofreading (Windows 0.92.0, one of the project's own add-ons as on Linux): the add-on's own
#   project in addons/translation-proofreading/source, built here with MSVC against the engine libraries of
#   QB_TRANSLATOR_DEPS (packaging/windows/win-ci.sh) and packed by its own script.
# Every package with libraries gets "platform": "windows-x64" and the file name <id>-windows.qbpkg.
# Add-ons without libraries (themes, templates, compile formats; W3) are built here too, as on Linux
# (templates from their outlines with qb_template), without a platform: <id>.qbpkg.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD=$1
QT=$2
OUT=$3
PY=$(command -v python3 || command -v python)
mkdir -p "$OUT"
STAGES="$OUT/.stage"
rm -rf "$STAGES"

pack() { # <id> <stage dir>
    "$PY" "$ROOT/tools/make-package.py" addon --platform windows-x64 "$2" "$OUT/$1-windows.qbpkg"
}

stage_copy() { # <addon dir> <stage dir>
    mkdir -p "$2"
    cp "$1/manifest.json" "$2/"
    if [ -d "$1/payload" ]; then cp -r "$1/payload" "$2/"; else mkdir -p "$2/payload"; fi
}

# ---- writing tools and the Word importer
for dir in "$ROOT"/addons/*/; do
    id=$(basename "$dir")
    [ -f "$dir/plugins.txt" ] || continue
    stage="$STAGES/$id"
    stage_copy "$dir" "$stage"
    mkdir -p "$stage/payload/plugins"
    while read -r lib; do
        lib=${lib%$'\r'}
        [ -z "$lib" ] && continue
        dll=${lib#lib}
        dll=${dll%.so}.dll
        cp "$BUILD/tool-plugins/$dll" "$stage/payload/plugins/"
    done < "$dir/plugins.txt"
    pack "$id" "$stage"
done

# ---- web page import: the plugin only (Qt's TLS plugin for Windows comes with the program)
id=import-web
stage="$STAGES/$id"
mkdir -p "$stage/payload/plugins" "$stage/payload/licenses"
cp "$ROOT/addons/$id/manifest.json" "$stage/"
cp "$BUILD/tool-plugins/qb-import-web.dll" "$stage/payload/plugins/"
cat > "$stage/payload/licenses/README.txt" <<'TEXT'
Files in this add-on ("Web Page Import", Windows)
=================================================

plugins/qb-import-web.dll is part of Quillbinder (fetching, the article finder, the window).
Secure (https) pages are fetched with Qt's TLS plugin for Windows (Schannel), which comes with
the program itself.
TEXT
pack "$id" "$stage"

# ---- what Qt's media plugins need (W4a, Qt 6.12: on Linux its FFmpeg backend also needs Qt Quick, Qml and OpenGL);
# into the results beside the add-ons, for W4c
{
    echo "dumpbin: $(command -v dumpbin.exe || command -v dumpbin || echo 'not found')"
    for f in "$QT"/plugins/multimedia/ffmpegmediaplugin.dll "$QT"/plugins/multimedia/windowsmediaplugin.dll "$QT/bin/Qt6Multimedia.dll"; do
        echo "== $(basename "$f")"
        # (options with "-": Git Bash's MSYS turns "/nologo" into a path)
        dumpbin.exe -nologo -dependents "$(cygpath -w "$f")" 2>&1 | tr -d '\r' | grep -iE '\.dll|error|warning' | sed 's/^ */   /' | head -40
    done
} > "$(dirname "$OUT")/media-dependents.txt" 2>&1 || true

# ---- Media Playback
id=media-playback
stage="$STAGES/$id"
P="$stage/payload"
mkdir -p "$P/plugins" "$P/media/qtplugins/multimedia" "$P/media/licenses"
cp "$BUILD/tool-plugins/qb-media.dll" "$P/plugins/"
cp "$BUILD/tool-plugins/media/qb-media-impl.dll" "$P/media/"
cp "$QT/bin/Qt6Multimedia.dll" "$P/media/"
cp "$QT/plugins/multimedia/windowsmediaplugin.dll" "$P/media/qtplugins/multimedia/"
cp "$ROOT/addons/media-playback/payload/media/licenses/Qt-LGPL-3.0.txt" \
   "$ROOT/addons/media-playback/payload/media/licenses/GPL-3.0.txt" "$P/media/licenses/"
QTVER=$(basename "$(dirname "$QT")")
cat > "$P/media/licenses/README.txt" <<TEXT
Libraries in this add-on ("Media Playback", Windows)
==================================================

The add-on's own code (plugins/qb-media.dll, media/qb-media-impl.dll) is part of Quillbinder.

media/Qt6Multimedia.dll, media/qtplugins/multimedia/windowsmediaplugin.dll
    Qt Multimedia $QTVER, as published by The Qt Company for Windows (MSVC, 64 bit).
    Licence: GNU LGPL 3.0 (Qt-LGPL-3.0.txt, which refers to GPL-3.0.txt).
    The source code is published by the Qt Project (https://download.qt.io/official_releases/qt/).
    Each library can be replaced by another build of the same version (same file name).

Audio and video are decoded by Windows itself (Media Foundation): this add-on carries no
decoders of its own.
TEXT
"$PY" - "$ROOT/addons/media-playback/manifest.json" "$stage/manifest.json" <<'PY'
import json, sys
m = json.load(open(sys.argv[1], encoding="utf-8"))
m["description"] = ("Plays audio and video files of the binder inside the program: play controls in the editor's "
                    "footer bar, Navigate > Media with keyboard shortcuts (Ctrl+Return plays or pauses while you type "
                    "in the other editor), pause and rewind for transcription, playing speed, timestamps. Brings Qt "
                    "Multimedia; the files are decoded by Windows itself (MP3, AAC, H.264, WMA, WAV, FLAC ... whatever "
                    "Windows plays; more formats come with codec extensions from the Microsoft Store).")
m["whatsNew"] = ["First version for Windows: decoding by Windows (Media Foundation)"]
json.dump(m, open(sys.argv[2], "w", encoding="utf-8"), indent=2, ensure_ascii=False)
PY
pack "$id" "$stage"

# ---- Extra Video and Audio Formats: Qt's FFmpeg (W3)
id=media-extra-formats
stage="$STAGES/$id"
E="$stage/payload/media-extra"
mkdir -p "$E/qtplugins/multimedia" "$E/lib" "$E/licenses"
cp "$QT/plugins/multimedia/ffmpegmediaplugin.dll" "$E/qtplugins/multimedia/"
# Windows 0.93.0: the FFmpeg the project builds (packaging/windows/win-ffmpeg.sh, QB_FFMPEG_WIN_DIR), under the DLL names
# of Qt's own (the same major versions: Qt's backend is linked against these names); Qt's own FFmpeg only for a build
# without it, and never in a release
FFSRC="$QT/bin"
FFBY="qt"
if [ -n "${QB_FFMPEG_WIN_DIR:-}" ]; then
    FFSRC="$(cygpath -u "$QB_FFMPEG_WIN_DIR")/bin"
    FFBY="project"
elif [ "${QB_WIN_STAGE:-}" = release ]; then
    echo "no FFmpeg of the project (QB_FFMPEG_WIN_DIR) for a release: add-on not made"
    exit 1
fi
for lib in avcodec avformat avutil swresample swscale; do
    q=$(ls "$QT/bin/" | grep -iE "^$lib-[0-9]+\.dll$" | head -1)
    f=$(ls "$FFSRC/" | grep -iE "^$lib-[0-9]+\.dll$" | head -1)
    [ -n "$f" ] || { echo "missing $lib in $FFSRC"; exit 1; }
    [ -z "$q" ] || [ "$q" = "$f" ] || { echo "FFmpeg's $f does not have the name Qt's backend loads ($q): add-on not made"; exit 1; }
    cp "$FFSRC/$f" "$E/lib/"
done
echo "FFmpeg DLLs from: $FFSRC ($FFBY)"
# what FFmpeg says about itself: version, license, configuration (the LGPL check)
"$PY" - "$(cygpath -w "$E/lib")" > "$E/licenses/ffmpeg-build.txt" <<'PY'
import ctypes, glob, os, sys
d = sys.argv[1]
os.add_dll_directory(d)
def lib(prefix):
    return ctypes.CDLL(glob.glob(os.path.join(d, prefix + "-*.dll"))[0])
avutil, avcodec, avformat = lib("avutil"), lib("avcodec"), lib("avformat")
for f in (avutil.av_version_info, avcodec.avcodec_license, avcodec.avcodec_configuration):
    f.restype = ctypes.c_char_p
print("FFmpeg version:", avutil.av_version_info().decode())
print("License:", avcodec.avcodec_license().decode())
print("Configuration:", avcodec.avcodec_configuration().decode())
PY
cat "$E/licenses/ffmpeg-build.txt"
if ! grep -q '^License: LGPL' "$E/licenses/ffmpeg-build.txt" || grep -qE -- '--enable-(gpl|nonfree|version3)' "$E/licenses/ffmpeg-build.txt"; then
    echo "FFmpeg of Qt is not a plain LGPL 2.1 build: add-on not made"
    exit 1
fi
ffver=$(sed -n 's/^FFmpeg version: //p' "$E/licenses/ffmpeg-build.txt" | tr -d '\r')
if [ "$FFBY" = project ]; then
    FFTEXT="built by the Quillbinder project with Microsoft Visual C++ (packaging/windows/win-ffmpeg.sh)
    from FFmpeg's own release, unchanged, with the configuration The Qt Company uses for Qt
    Multimedia $QTVER and zlib linked in."
    FFBYTEXT="the Quillbinder project with the configuration of Qt Multimedia"
else
    FFTEXT="as built by The Qt Company for Qt Multimedia $QTVER (installed with Qt's
    \"qtmultimedia\" module for MSVC 2022, 64 bit), unchanged."
    FFBYTEXT="The Qt Company for Qt Multimedia"
fi
cp "$ROOT/addons/media-extra-formats/payload/media-extra/licenses/FFmpeg-LGPL-2.1.txt" "$E/licenses/"
cp "$ROOT/addons/media-playback/payload/media/licenses/Qt-LGPL-3.0.txt" \
   "$ROOT/addons/media-playback/payload/media/licenses/GPL-3.0.txt" "$E/licenses/"
cat > "$E/licenses/README.txt" <<TEXT
Libraries in this add-on ("Extra Video and Audio Formats", Windows)
==================================================================

lib/avcodec, avformat, avutil, swresample, swscale (*.dll)
    FFmpeg $ffver, $FFTEXT Licence: GNU LGPL 2.1 or later
    (FFmpeg-LGPL-2.1.txt). How it was built (FFmpeg's own report): ffmpeg-build.txt.
    Source code: the release "Third-party source code" of Quillbinder; FFmpeg's own sources:
    https://ffmpeg.org and https://github.com/FFmpeg/FFmpeg. Each DLL can be replaced by another
    build of the same FFmpeg version (same file name).

qtplugins/multimedia/ffmpegmediaplugin.dll
    Qt Multimedia's FFmpeg backend, Qt $QTVER. Licence: GNU LGPL 3.0 (Qt-LGPL-3.0.txt, which
    refers to GPL-3.0.txt).

Some formats this add-on plays (H.264, H.265, AAC and others) are covered by patents in some
countries; whether a patent license is needed to use them depends on the country.
TEXT
"$PY" - "$ROOT/addons/media-extra-formats/manifest.json" "$stage/manifest.json" "$ffver" "$FFBYTEXT" "$FFBY" <<'PY'
import json, sys
m = json.load(open(sys.argv[1], encoding="utf-8"))
m["description"] = ("Lets the add-on \"Media Playback\" (2.0 or newer) play with FFmpeg: besides what Windows plays, "
                    "also Ogg Vorbis, Opus, WebM, Matroska and many more, including formats that are licensed under "
                    "patents (H.264, H.265 (HEVC), AAC, AC-3 ...). Brings FFmpeg " + sys.argv[3] + " (LGPL) as built by "
                    + sys.argv[4] + ", and Qt's FFmpeg backend. While it is installed and switched on, "
                    "it is used instead of the decoders of Windows. Kept apart so that it can be left out: everything "
                    "else works without it. Whether a patent license is needed to use these formats depends on the country.")
m["whatsNew"] = (["FFmpeg " + sys.argv[3] + " with its security fixes (Windows 0.93.0; built by the project: Qt 6.12.1 "
                  "for Windows brings FFmpeg 9.0.2)"] if sys.argv[5] == "project"
                 else ["FFmpeg " + sys.argv[3] + " as Qt Multimedia brings it (a build without the project's FFmpeg)"])
json.dump(m, open(sys.argv[2], "w", encoding="utf-8"), indent=2, ensure_ascii=False)
PY
pack "$id" "$stage"
# both media add-ons in one step, as media-all-formats.qbpkg on Linux
"$PY" "$ROOT/tools/make-package.py" bundle --id media-all-formats --name "Media Playback and Extra Formats" --version 1.0 \
    --description "Audio and video in the editor, in the commonly used formats, in one package: installs the add-ons \"Media Playback\" (the decoders of Windows) and \"Extra Video and Audio Formats\" (FFmpeg, also formats licensed under patents). Whether a patent license is needed to use those formats depends on the country." \
    --whats-new "Both media add-ons in one package (Windows)" \
    "$OUT/media-playback-windows.qbpkg" "$OUT/media-extra-formats-windows.qbpkg" "$OUT/media-all-formats-windows.qbpkg"

# ---- Speech Transcription (W4c, 2026-11-12; Windows 0.100.0 as on Linux since 1.10): the tool, its engine and Qt
# Multimedia for the microphone; recognition runs in the AI engine package (whisper.cpp is no longer inside this add-on).
# The test recording comes from the engine pack (QB_WHISPER_DIR = QB_AI_ENGINE_DIR in win-ci.sh).
id=speech-transcription
W=${QB_WHISPER_DIR:-}
if [ -n "$W" ] && [ -f "$W/samples/jfk.wav" ] && [ -f "$BUILD/tool-plugins/speech/qb-speech-impl.dll" ]; then
    stage="$STAGES/$id"
    stage_copy "$ROOT/addons/$id" "$stage"
    P="$stage/payload"
    mkdir -p "$P/plugins" "$P/speech/samples" "$P/speech/licenses"
    cp "$BUILD/tool-plugins/qb-speech.dll" "$P/plugins/"
    cp "$BUILD/tool-plugins/speech/qb-speech-impl.dll" "$P/speech/"
    cp "$QT/bin/Qt6Multimedia.dll" "$P/speech/"
    [ -f "$QT/bin/Qt6Concurrent.dll" ] && cp "$QT/bin/Qt6Concurrent.dll" "$P/speech/"
    cp "$W/samples/jfk.wav" "$P/speech/samples/"
    cp "$ROOT/addons/media-playback/payload/media/licenses/Qt-LGPL-3.0.txt" \
       "$ROOT/addons/media-playback/payload/media/licenses/GPL-3.0.txt" "$P/speech/licenses/"
    QTVER=$(basename "$(dirname "$QT")")
    cat > "$P/speech/licenses/README.txt" <<TEXT
Libraries in this add-on ("Speech Transcription", Windows)
=========================================================

The add-on's own code (plugins/qb-speech.dll, speech/qb-speech-impl.dll) is part of Quillbinder.
Speech recognition itself (whisper.cpp with ggml) is not part of this add-on since 1.10: it is in
the package "AI Engine", which Quillbinder shares between its AI functions.

speech/samples/jfk.wav
    The test recording of the model check: from President John F. Kennedy's inaugural address
    (1961), a work of the United States government (public domain), as whisper.cpp ships it.

speech/Qt6Multimedia.dll (and Qt6Concurrent.dll where Qt has it)
    Qt Multimedia $QTVER (the microphone), as published by The Qt Company for Windows (MSVC,
    64 bit), unchanged; the same Qt as the program. Licence: GNU LGPL 3.0 (Qt-LGPL-3.0.txt, which
    refers to GPL-3.0.txt). The source code is published by the Qt Project
    (https://download.qt.io/official_releases/qt/).

The model is not part of the add-on: the program downloads it from the settings page.
TEXT
    pack "$id" "$stage"
else
    echo "speech-transcription: left out (the engine pack's test recording in QB_WHISPER_DIR or the speech engine is missing)"
fi

# ---- the engine packages (Windows 0.100.0): ai-engine (qbai.dll with ggml, whisper.cpp, qwentts.cpp; Vulkan),
# handwriting-engine (ONNX Runtime) and (Windows 0.104.0) voice-engine (libqbvoice), as on Linux
# (addons/<id>/stage.sh); the program downloads them from Windows' own release (ai::engineAsset: <id>-windows.qbpkg).
E=${QB_AI_ENGINE_DIR:-}
O=${QB_ONNXRUNTIME_DIR:-}
id=ai-engine
if [ -n "$E" ] && [ -f "$BUILD/qbai/qbai.dll" ] && [ -f "$E/version.txt" ]; then
    stage="$STAGES/$id"
    stage_copy "$ROOT/addons/$id" "$stage"
    L="$stage/payload/engine/lib"
    LIC="$stage/payload/engine/licenses"
    mkdir -p "$L" "$LIC"
    cp "$BUILD/qbai/qbai.dll" "$L/"
    cp "$E"/bin/*.dll "$L/"
    rm -f "$LIC/llamafile-sgemm-MIT.txt.orig"
    cp "$E"/licenses/LICENSE-*.txt "$LIC/"
    VK="without the Vulkan module"
    [ -f "$L/ggml-vulkan.dll" ] && VK="with the Vulkan module ggml-vulkan.dll (it needs the graphics driver's vulkan-1.dll and is loaded only where that is there)"
    cat > "$LIC/README.txt" <<TEXT
Libraries in the package "AI Engine" (Windows)
=============================================
Built from their sources at fixed versions with Microsoft Visual C++ by
packaging/windows/win-ai-engine.sh of the Quillbinder source ($(cat "$E/version.txt")).

engine/lib/qbai.dll
    Quillbinder's own wrapper (engines/qbai), part of Quillbinder (GPL-3.0-or-later).
    It holds miniaudio (public domain or MIT-0, miniaudio.txt) and Sonic (Apache-2.0, LICENSE-sonic.txt).
engine/lib/ggml.dll, ggml-base.dll, ggml-cpu-*.dll, ggml-vulkan.dll
    ggml (github.com/ggml-org/ggml), MIT (LICENSE-ggml.txt): one compute module per processor generation,
    $VK. Its CPU code holds llamafile's sgemm (MIT, llamafile-sgemm-MIT.txt).
engine/lib/whisper.dll
    whisper.cpp (github.com/ggml-org/whisper.cpp), MIT (LICENSE-whisper.cpp.txt).
engine/lib/qwentts.dll
    qwentts.cpp (github.com/ServeurpersoCom/qwentts.cpp), MIT (LICENSE-qwentts.cpp.txt).
The models are not part of the package: the settings pages download them.
TEXT
    pack "$id" "$stage"
else
    echo "ai-engine: left out (the engine pack in QB_AI_ENGINE_DIR or qbai.dll is missing)"
fi
id=handwriting-engine
if [ -n "$O" ] && [ -f "$O/bin/onnxruntime.dll" ]; then
    stage="$STAGES/$id"
    stage_copy "$ROOT/addons/$id" "$stage"
    L="$stage/payload/engine/lib"
    LIC="$stage/payload/engine/licenses"
    mkdir -p "$L" "$LIC"
    cp "$O/bin/onnxruntime.dll" "$L/"
    cp "$O"/licenses/* "$LIC/" 2>/dev/null || true
    cp "$O/README.txt" "$LIC/SOURCE-onnxruntime.txt"
    cat > "$LIC/README.txt" <<TEXT
Libraries in the package "Handwriting Engine" (Windows)
======================================================
engine/lib/onnxruntime.dll
    ONNX Runtime ($(cat "$O/version.txt")) by Microsoft (github.com/microsoft/onnxruntime), Microsoft's own
    build for Windows x64, unchanged, from the Maven Central package com.microsoft.onnxruntime:onnxruntime
    (SOURCE-onnxruntime.txt names the file and its SHA-256), fetched by packaging/windows/win-onnxruntime.sh.
    Licence: MIT (LICENSE-onnxruntime.txt); the notices of the parts it holds are in this folder.
The models are not part of the package: the settings page of Handwriting downloads them.
TEXT
    pack "$id" "$stage"
else
    echo "handwriting-engine: left out (ONNX Runtime in QB_ONNXRUNTIME_DIR is missing)"
fi
# Windows 0.104.0 (item 199): voice-engine (libqbvoice, Read Aloud's small voices Pocket TTS and Phonon: qbvoice.dll and
# qbvoice-avx2.dll of tools/build-qbvoice.sh windows, QB_QBVOICE_DIR) in place of kokoro-engine, as on Linux since 0.102.0
Q=${QB_QBVOICE_DIR:-}
id=voice-engine
if [ -n "$Q" ] && [ -f "$Q/lib/qbvoice.dll" ] && [ -f "$Q/lib/qbvoice-avx2.dll" ] && [ -f "$Q/licenses/THIRD-PARTY-qbvoice.txt" ]; then
    stage="$STAGES/$id"
    stage_copy "$ROOT/addons/$id" "$stage"
    rm -f "$stage/stage.sh" "$stage/may-be-missing"
    L="$stage/payload/engine/lib"
    LIC="$stage/payload/engine/licenses"
    mkdir -p "$L" "$LIC"
    cp "$Q/lib/qbvoice.dll" "$Q/lib/qbvoice-avx2.dll" "$L/"
    cp "$Q/licenses/THIRD-PARTY-qbvoice.txt" "$Q/licenses/LICENSE-pocket-tts.txt" "$LIC/"
    cat > "$LIC/README.txt" <<TEXT
Libraries in the package "Small Voices Engine" (Windows)
=======================================================
engine/lib/qbvoice.dll, engine/lib/qbvoice-avx2.dll
    $(cat "$Q/version.txt"): the same library built twice with Microsoft Visual C++'s linker by tools/build-qbvoice.sh,
    for every processor with SSE4.2 and for processors with AVX2. Quillbinder's engine of Read Aloud's small voices
    (engines/qbvoice, part of Quillbinder, GPL-3.0-or-later). It holds, linked statically, the crate ptts by Gradium
    (Phonon's and Pocket TTS' model code, MIT or Apache-2.0) and the Rust crates it is built from: THIRD-PARTY-qbvoice.txt
    names every crate with its license and holds the license texts. A part of it is adapted from Kyutai's pocket-tts
    (MIT License, LICENSE-pocket-tts.txt). The crates' sources are those of crates.io at the versions pinned in
    engines/qbvoice/Cargo.lock.
The voices are not part of the package: the settings page of Read Aloud downloads them from Hugging Face (Pocket TTS by
Kyutai, CC BY 4.0; Phonon by Gradium, Apache License 2.0).
TEXT
    pack "$id" "$stage"
else
    echo "voice-engine: left out (qbvoice.dll, qbvoice-avx2.dll or their licenses in QB_QBVOICE_DIR are missing)"
fi

# ---- Translation and Proofreading (Windows 0.92.0): a project of its own (addons/translation-proofreading/source,
# its notes: DEVELOPING.md, "Windows"), built as a release build (no test switches) against Qt and the engine libraries
# oneDNN, CTranslate2 and SentencePiece; its own script stages the payload, the libraries' license texts and the
# manifest for Windows. Left out, with a line in the log, when the engine libraries are not there.
id=translation-proofreading
TP="$ROOT/addons/$id"
TPD=${QB_TRANSLATOR_DEPS:-}
build_translator() {
    cmp -s "$TP/manifest.json" "$TP/source/packaging/manifest.json" \
        || { echo "$id: FAILED, manifest.json and source/packaging/manifest.json differ"; return 1; }
    local TB="$BUILD/translator" launcher=()
    command -v sccache > /dev/null && launcher=(-DCMAKE_C_COMPILER_LAUNCHER=sccache -DCMAKE_CXX_COMPILER_LAUNCHER=sccache)
    cmake -S "$(cygpath -m "$TP/source")" -B "$(cygpath -m "$TB")" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER=cl.exe -DCMAKE_CXX_COMPILER=cl.exe "${launcher[@]}" -DCMAKE_PREFIX_PATH="$QT" \
        -DTP_DEPS_DIR="$(cygpath -m "$TPD/install")" -DTP_TEST_SWITCHES=OFF > "$TB.configure.log" 2>&1 \
        || { echo "$id: FAILED, configure"; tail -30 "$TB.configure.log"; return 1; }
    cmake --build "$(cygpath -m "$TB")" > "$TB.build.log" 2>&1 \
        || { echo "$id: FAILED, build"; grep -E ': (fatal )?error [A-Z]+[0-9]+|error LNK|FAILED:' "$TB.build.log" | sort -u | head -40; return 1; }
    bash "$TP/source/tests/check-exports-windows.sh" "$TB" || { echo "$id: FAILED, its libraries export more than they should"; return 1; }
    rm -rf "$OUT/.tp"
    TP_DEPS="$TPD" bash "$TP/source/packaging/make-addon-windows.sh" "$TB" "$OUT/.tp" || { echo "$id: FAILED, packing"; return 1; }
    mv "$OUT/.tp"/translation-proofreading-*-windows.qbpkg "$OUT/$id-windows.qbpkg" || return 1
    rm -rf "$OUT/.tp"
    echo "$id: built, $(du -k "$OUT/$id-windows.qbpkg" | cut -f1) KiB"
}
tp_failed=0
if [ -n "$TPD" ] && [ -f "$TPD/install/lib/ctranslate2.lib" ]; then
    build_translator || tp_failed=1
else
    echo "$id: left out (its engine libraries are missing: QB_TRANSLATOR_DEPS)"
fi

# ---- the spelling dictionaries (Windows 0.95.0, to-do item 102): the same add-ons as on Linux, without a platform
# (Windows has no system dictionaries; English and German come with the program, packaging/windows/win-dictionaries.sh).
# Each add-on's stage.sh (tools/stage-dictionary.sh) fetches LibreOffice's files at the pinned tag and checks their
# SHA-256 sums; a file that changed stops the build, as on Linux.
for dir in "$ROOT"/addons/dictionary-*/; do
    id=$(basename "$dir")
    stage="$STAGES/$id"
    stage_copy "$dir" "$stage"
    bash "$dir/stage.sh" "$BUILD" "$stage"
    "$PY" "$ROOT/tools/make-package.py" addon "$stage" "$OUT/$id.qbpkg"
done

# ---- add-ons without libraries (W3): as packaging/linux/build-addons.sh makes them on Linux
for dir in "$ROOT"/addons/*/; do
    id=$(basename "$dir")
    [ -f "$dir/plugins.txt" ] || [ -x "$dir/stage.sh" ] || [ -f "$dir/stage.sh" ] && continue
    case "$id" in import-web|media-*|tool-*) continue ;; esac
    stage="$STAGES/$id"
    stage_copy "$dir" "$stage"
    tpl() { ( cd "$BUILD" && PATH="$(cygpath -u "$QT")/bin:$PATH" QT_QPA_PLATFORM=offscreen ./qb_template.exe "$(cygpath -w "$1")" "$(cygpath -w "$2")" ); }
    if [ -f "$dir/outline.json" ]; then
        mkdir -p "$stage/payload/templates"
        tpl "$dir/outline.json" "$stage/payload/templates/${id#template-}.zip"
    fi
    if [ -d "$dir/outlines" ]; then
        mkdir -p "$stage/payload/templates"
        for outline in "$dir"/outlines/*.json; do
            tpl "$outline" "$stage/payload/templates/$(basename "${outline%.json}").zip"
        done
    fi
    "$PY" "$ROOT/tools/make-package.py" addon "$stage" "$OUT/$id.qbpkg"
done

rm -rf "$STAGES"
ls -l "$OUT"
# (0.92.0) a translator that failed to build fails this step, after everything else was made
[ $tp_failed -eq 0 ]
