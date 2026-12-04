# espeak-ng 1.51's library for Windows (MSVC), static, the text-to-phonemes part only: the Windows counterpart of what
# tools/get-espeak.sh builds on Linux with espeak-ng's own configure (--disable-shared --without-pcaudiolib --without-sonic
# --without-speechplayer --without-klatt --without-mbrola --without-async). The source list is the one of the source's
# Makefile.am (src_libespeak_ng_la_SOURCES without klatt, sPlayer, speechPlayer, mbrowrap, espeak_command, event, fifo).
# packaging/windows/win-espeak.sh runs it; compat/ holds the few POSIX names the library uses (unistd.h, strings.h,
# endian.h).
#
#   cmake -S packaging/windows/espeak -B <build> -DESPEAK_SRC=<espeak-ng source folder> -DESPEAK_VERSION=1.51
cmake_minimum_required(VERSION 3.16)
project(qb_espeak_ng LANGUAGES C)
if(NOT ESPEAK_SRC)
  message(FATAL_ERROR "give -DESPEAK_SRC=<the espeak-ng source folder>")
endif()
set(S "${ESPEAK_SRC}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/config/config.h"
  "#define PACKAGE_VERSION \"${ESPEAK_VERSION}\"\n#define PATH_ESPEAK_DATA \"\"\n")
set(SOURCES
  src/ucd-tools/src/case.c src/ucd-tools/src/categories.c src/ucd-tools/src/ctype.c src/ucd-tools/src/proplist.c
  src/ucd-tools/src/scripts.c src/ucd-tools/src/tostring.c
  src/libespeak-ng/compiledata.c src/libespeak-ng/compiledict.c src/libespeak-ng/compilembrola.c
  src/libespeak-ng/dictionary.c src/libespeak-ng/encoding.c src/libespeak-ng/error.c src/libespeak-ng/espeak_api.c
  src/libespeak-ng/ieee80.c src/libespeak-ng/intonation.c src/libespeak-ng/mnemonics.c src/libespeak-ng/numbers.c
  src/libespeak-ng/readclause.c src/libespeak-ng/phoneme.c src/libespeak-ng/phonemelist.c src/libespeak-ng/setlengths.c
  src/libespeak-ng/soundicon.c src/libespeak-ng/spect.c src/libespeak-ng/speech.c src/libespeak-ng/ssml.c
  src/libespeak-ng/synthdata.c src/libespeak-ng/synthesize.c src/libespeak-ng/synth_mbrola.c src/libespeak-ng/translate.c
  src/libespeak-ng/tr_languages.c src/libespeak-ng/voices.c src/libespeak-ng/wavegen.c)
list(TRANSFORM SOURCES PREPEND "${S}/")
add_library(espeak-ng STATIC ${SOURCES})
# ESPEAK_NG_STATIC: the headers' Windows branch (dllexport / dllimport) is switched off by win-espeak.sh's one-line change,
# so that the library's functions are plain symbols inside libqbkokoro (as -Wl,--exclude-libs,ALL keeps them on Linux)
target_compile_definitions(espeak-ng PUBLIC ESPEAK_NG_STATIC PRIVATE _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS _USE_MATH_DEFINES)
target_include_directories(espeak-ng PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/config" "${CMAKE_CURRENT_SOURCE_DIR}/compat"
  "${S}/src/include" "${S}/src/ucd-tools/src/include" "${S}/src/libespeak-ng")
if(MSVC)
  # /utf-8: the sources are UTF-8; /W1: the library's own warnings are not ours
  # /FI: compat/unistd.h in every file, since error.c uses strerror_r without including it (it finds it in glibc's string.h)
  target_compile_options(espeak-ng PRIVATE /utf-8 /W1 "/FI${CMAKE_CURRENT_SOURCE_DIR}/compat/unistd.h")
endif()
install(TARGETS espeak-ng ARCHIVE DESTINATION lib)
install(FILES "${S}/src/include/espeak-ng/espeak_ng.h" "${S}/src/include/espeak-ng/speak_lib.h"
  "${S}/src/include/espeak-ng/encoding.h" DESTINATION include/espeak-ng)
